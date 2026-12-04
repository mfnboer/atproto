// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "client.h"
#include "xjson.h"
#include "lexicon/com_atproto_admin.h"
#include "lexicon/com_atproto_identity.h"
#include "lexicon/lexicon.h"
#include <QTimer>
#include <QUrl>
#include <QUuid>

namespace ATProto
{

using namespace std::chrono_literals;

#define SERVICE_KEY_ATPROTO_LABELER QStringLiteral("atproto_labeler")
#define SERVICE_KEY_BSKY_FEEDGEN QStringLiteral("bsky_fg")

static constexpr char const* ERROR_INVALID_JSON = "InvalidJson";
static constexpr char const* ERROR_INVALID_SESSION = "InvalidSession";

static constexpr auto AUTO_REFRESH_INTERVAL = 299s;

static QString boolValue(bool value)
{
    return value ? QStringLiteral("true") : QStringLiteral("false");
}

static void addOptionalIntParam(Xrpc::NetworkThread::Params& params, const QString& name, std::optional<int> value, int min, int max)
{
    if (value)
    {
        if (*value < min || *value > max)
        {
            qWarning() << "Out of range:" << name << "value:" << * value << "min:" << min << "max:" << max;
            Q_ASSERT(false);
            throw InvalidRequest(QString("Invalid %1 value %2").arg(name, *value));
        }

        params.append({name, QString::number(*value)});
    }
}

static void addOptionalStringParam(Xrpc::NetworkThread::Params& params, const QString& name,
                                   const std::optional<QString>& value)
{
    if (value)
        params.append({name, *value});
}

static void addOptionalDateTimeParam(Xrpc::NetworkThread::Params& params, const QString& name,
                                 const std::optional<QDateTime>& value)
{
    if (value)
        params.append({name, value->toUTC().toString(Qt::ISODateWithMs)});
}

static void addOptionalBoolParam(Xrpc::NetworkThread::Params& params, const QString& name,
                                 const std::optional<bool>& value)
{
    if (value)
        params.append({name, boolValue(*value)});
}

static void addStringListParam(Xrpc::NetworkThread::Params& params, const QString& name,
                               const QStringList& list)
{
    for (const auto& str : list)
        params.append({name, str});
}

ServiceInfo::ServiceInfo(const QString& name, const QString& service) :
    mName(name),
    mService(service)
{
}

const std::vector<ServiceInfo> Client::SERIVCE_APP_VIEW_LIST =
{
    { "Bluesky (default)", "did:web:api.bsky.app#bsky_appview" },
    { "Blacksky", "did:web:api.blacksky.community#bsky_appview" },
    { "Eurosky", "did:web:api.eurosky.network#bsky_appview" },
    { "PDS chooses", "" }
};

const QString Client::SERVICE_APP_VIEW = Client::SERIVCE_APP_VIEW_LIST[0].mService;

Client::SharedPtr Client::createPublicApiClient(QObject* parent)
{
    auto xrpc = std::make_unique<Xrpc::Client>(PUBLIC_API_HOST);
    auto client = std::make_shared<Client>(std::move(xrpc), parent);
    return client;
}

Client::Client(std::unique_ptr<Xrpc::Client>&& xrpc, QObject* parent) :
    QObject(parent),
    mXrpc(std::move(xrpc))
{
    mAutoRefreshIntialDelayTimer.setSingleShot(true);

    connect(&mAutoRefreshIntialDelayTimer, &QTimer::timeout, this, [this]{ mAutoRefreshTimer.start(AUTO_REFRESH_INTERVAL); });
    connect(&mAutoRefreshTimer, &QTimer::timeout, this, [this]{ autoRefreshSession(); });
}

void Client::setServiceAppView(const QString& service)
{
    qDebug() << "Service app view:" << service << getSessionDid();
    mServiceAppView = service;
}

void Client::setServiceChat(const QString& service)
{
    qDebug() << "Service chat:" << service << getSessionDid();;
    mServiceChat = service;
}

void Client::setServiceHostVideo(const QString& host)
{
    qDebug() << "Service video host:" << host << getSessionDid();;
    mServiceHostVideo = host;
    mXrpc->setVideoHost(host);
}

void Client::setServiceDidVideo(const QString& did)
{
    qDebug() << "Service video did:" << did << getSessionDid();;
    mServiceDidVideo = did;
}

void Client::setServiceModeration(const QString& service)
{
    qDebug() << "Service moderation:" << service << getSessionDid();;
    mServiceModeration = service;
}

void Client::setDpopNonces(const QString& pdsDpopNonce, const QString& authDpopNonce)
{
    qDebug() << "pdsDpopNonce:" << pdsDpopNonce << "authDpopNonce:" << authDpopNonce;
    mXrpc->setDpopNonces(pdsDpopNonce, authDpopNonce);
}

void Client::setOAuthNewTokensCb(const Xrpc::NetworkThread::NewTokensCb& cb)
{
    mXrpc->setOAuthNewTokensCb(cb);
}

bool Client::setLabelerDids(const std::unordered_set<QString>& dids)
{
    if (dids.size() > MAX_LABELERS)
    {
        qDebug() << "Too many labelers:" << dids.size();
        return false;
    }

    if (mLabelerDids == dids)
    {
        qDebug() << "No change";
        return false;
    }

    mLabelerDids = dids;
    setAcceptLabelersHeaderValue();
    return true;
}

bool Client::addLabelerDid(const QString& did)
{
    if (mLabelerDids.size() >= MAX_LABELERS)
    {
        qWarning() << "Maximum labelers reached:" << mLabelerDids.size();
        return false;
    }

    mLabelerDids.insert(did);
    setAcceptLabelersHeaderValue();
    return true;
}

void Client::removeLabelerDid(const QString& did)
{
    mLabelerDids.erase(did);
    setAcceptLabelersHeaderValue();
}

void Client::updateSessionTokens(const QString& accessJwt, const QString& refreshJwt)
{
    if (mSession)
    {
        qDebug() << "Update tokens:" << mSession->mDid << "access:" << accessJwt << "refresh:" << refreshJwt;
        mSession->mAccessJwt = accessJwt;
        mSession->mRefreshJwt = refreshJwt;
    }
    else
    {
        qWarning() << "No session";
    }
}

void Client::updateSession2FA(bool enabled)
{
    if (mSession)
    {
        qDebug() << "Update 2FA:" << enabled;
        mSession->mEmailAuthFactor = enabled;
    }
    else
    {
        qWarning() << "No session";
    }
}

void Client::updateSessionEmailConfirmed(bool confirmed)
{
    if (mSession)
    {
        qDebug() << "Confirmed:" << confirmed;
        mSession->mEmailConfirmed = confirmed;
    }
    else
    {
        qWarning() << "No session";
    }
}

void Client::updateSessionEmail(const QString& email)
{
    if (mSession)
    {
        qDebug() << "Email:" << email;
        mSession->mEmail = email;
    }
    else
    {
        qWarning() << "No session";
    }
}

QString Client::getSessionDid() const
{
    return mSession ? mSession->mDid : "";
}

void Client::createSession(const QString& user, const QString& pwd,
                           const std::optional<QString>& authFactorToken,
                           const SuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->enableOAuth(false);

    setPdsFromUser(user,
        [this, presence=getPresence(), user, pwd, authFactorToken, successCb, errorCb]{
            if (presence)
                createSessionContinue(user, pwd, authFactorToken, successCb, errorCb);
        },
        errorCb);
}

void Client::createSessionContinue(const QString& user, const QString& pwd,
                                   const std::optional<QString>& authFactorToken,
                                   const SuccessCb& successCb, const ErrorCb& errorCb)
{
    mSession = nullptr;
    QJsonObject root;
    root.insert("identifier", user);
    root.insert("password", pwd);
    XJsonObject::insertOptionalJsonValue(root, "authFactorToken", authFactorToken);
    QJsonDocument json(root);

    mXrpc->post("com.atproto.server.createSession", json, {},
        [this, presence=getPresence(), successCb](ComATProtoServer::Session::SharedPtr session){
            if (!presence)
                return;

            qDebug() << "Session created:" << session->mDid;
            mSession = std::move(session);
            mXrpc->setPDSFromSession(*mSession);

            if (successCb)
                successCb();
        },
        failure(errorCb));
}

void Client::deleteSession(const SuccessCb& successCb, const ErrorCb& errorCb)
{
    if (!mSession)
    {
        qWarning() << "There is no session";
        return;
    }

    if (mXrpc->isOAuthEnabled())
    {
        deleteSessionOAuth(successCb);
        return;
    }

    mXrpc->post("com.atproto.server.deleteSession", {}, {},
        [this, presence=getPresence(), successCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Delete session reply:" << reply;
            clearSession();

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::deleteSessionOAuth(const SuccessCb& successCb)
{
    mXrpc->oauthLogout(mSession->mAccessJwt, mSession->mRefreshJwt,
        [this, presence=getPresence(), successCb]{
            clearSession();

            if (successCb)
                successCb();
        });
}

void Client::resumeSession(const ComATProtoServer::Session& session,
                           const SuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->setPDSFromDid(session.mDid,
        [this, presence=getPresence(), session, successCb, errorCb]{
            if (presence)
                resumeSessionContinue(session, successCb, errorCb);
        },
        [errorCb](const QString& error){
            if (errorCb)
                errorCb(ATProtoErrorMsg::PDS_NOT_FOUND, error);
        });
}

void Client::resumeSessionContinue(const ComATProtoServer::Session& session,
    const SuccessCb& successCb, const ErrorCb& errorCb)
{
    if (session.mAccessJwt.isEmpty())
    {
        qDebug() << "No access token";
        QTimer::singleShot(0, this, [errorCb]{
            if (errorCb)
                errorCb(ATProtoErrorMsg::EXPIRED_TOKEN, "No access token");
        });

        return;
    }

    mXrpc->get("com.atproto.server.getSession", {}, {},
        [this, presence=getPresence(), session, successCb, errorCb](ComATProtoServer::GetSessionOutput::SharedPtr resumed){
            if (!presence)
                return;

            qDebug() << "Got session:" << resumed->mDid;

            if (resumed->mDid == session.mDid)
            {
                qDebug() << "Session resumed";
                mSession = std::make_shared<ComATProtoServer::Session>(session);
                mSession->mHandle = resumed->mHandle;
                mSession->mEmail = resumed->mEmail;
                mSession->mEmailConfirmed = resumed->mEmailConfirmed;
                mSession->mEmailAuthFactor = resumed->mEmailAuthFactor;
                mSession->mDidDoc = resumed->mDidDoc;
                mXrpc->setPDSFromSession(*mSession);

                if (successCb)
                    successCb();
            }
            else
            {
                const auto msg = QString("Session did(%1) does not match resumed did(%2)").arg(
                    session.mDid, resumed->mDid);
                qWarning() << msg;

                if (errorCb)
                    errorCb(ERROR_INVALID_SESSION, msg);
            }
        },
        failure(errorCb),
        session.mAccessJwt);
}

void Client::resumeAndRefreshSession(const ComATProtoServer::Session& session,
                                     const SuccessCb& successCb, const ResumeAndRefreshSessionErrorCb& errorCb)
{
    resumeAndRefreshSessionContinue(false, session, successCb, errorCb);
}

void Client::resumeAndRefreshSessionContinue(bool retry, const ComATProtoServer::Session& session,
                                     const SuccessCb& successCb, const ResumeAndRefreshSessionErrorCb& errorCb)
{
    qDebug() << "Resume session:" << session.mHandle << "did:" << session.mDid << "retry:" << retry;

    resumeSession(session,
        [this, presence=getPresence(), retry, successCb, errorCb]{
            if (!presence)
                return;

            qDebug() << "Session resumed:" << mSession->mHandle << "did:" << mSession->mDid << "retry:" << retry;

            if (!retry)
            {
                refreshSession(
                    [this, successCb]{
                        qDebug() << "Session refreshed:" << mSession->mHandle << "did:" << mSession->mDid;

                        if (successCb)
                            successCb();
                    },
                    [this, errorCb](const QString& error, const QString& msg){
                        qDebug() << "Session could not be refreshed:" << error << " - " << msg;
                        const QString accessJwt = authToken();
                        const QString refreshJwt = refreshToken();
                        clearSession();

                        if (errorCb)
                        {
                            if (ATProtoErrorMsg::isTokenFailure(error))
                                errorCb(error, msg, "", "");
                            else
                                errorCb(error, msg, accessJwt, refreshJwt);
                        }
                    });
            }
            else
            {
                if (successCb)
                    successCb();
            }
        },
        [this, presence=getPresence(), retry, session, successCb, errorCb](const QString& error, const QString& msg){
            qDebug() << "Session could not be resumed:" << error << " - " << msg << "handle:" << session.mHandle << "did:" << session.mDid << "retry:" << retry;

            if (!presence)
                return;

            if (!retry && ATProtoErrorMsg::isTokenFailure(error))
            {
                setSession(std::make_shared<ATProto::ComATProtoServer::Session>(session));

                refreshSession(
                    [this, presence, successCb, errorCb]{
                        if (!presence)
                            return;

                        qDebug() << "Session refreshed:" << mSession->mHandle << "did:" << mSession->mDid;
                        resumeAndRefreshSessionContinue(true, *mSession, successCb, errorCb);
                    },
                    [this, presence, errorCb](const QString& error, const QString& msg){
                        if (!presence)
                            return;

                        qDebug() << "Session could not be refreshed:" << error << " - " << msg;
                        const QString refreshJwt = refreshToken();
                        clearSession();

                        if (errorCb)
                        {
                            if (ATProtoErrorMsg::isTokenFailure(error))
                                errorCb(error, msg, "", "");
                            else
                                errorCb(error, msg, "", refreshJwt);
                        }
                    }
                );
            }
            else
            {
                clearSession();

                if (errorCb)
                {
                    if (ATProtoErrorMsg::isTokenFailure(error))
                    {
                        // For some reason the access token does not work, let the caller
                        // invalidate it and retry refresh later
                        qWarning() << "Failed to resume session after retry:" << error << " - " << msg;
                        errorCb(error, msg, "", session.mRefreshJwt);
                    }
                    else if (error == ERROR_INVALID_SESSION)
                    {
                        errorCb(error, msg, "", "");
                    }
                    else
                    {
                        errorCb(error, msg, session.mAccessJwt, session.mRefreshJwt);
                    }
                }
            }
        });
}

void Client::refreshSession(const SuccessCb& successCb, const ErrorCb& errorCb)
{
    if (mXrpc->isOAuthEnabled())
    {
        refreshSessionOAuth(successCb, errorCb);
        return;
    }

    mXrpc->post("com.atproto.server.refreshSession", {}, {},
        [this, presence=getPresence(), successCb, errorCb](ComATProtoServer::Session::SharedPtr refreshed){
            if (!presence)
                return;

            qDebug() << "Refresh session reply:" << refreshed->mDid;

            if (refreshed->mDid == mSession->mDid)
            {
                qDebug() << "Session refreshed";
                mSession->mAccessJwt = refreshed->mAccessJwt;
                mSession->mRefreshJwt = refreshed->mRefreshJwt;
                mSession->mHandle = refreshed->mHandle;
                mSession->mDidDoc = refreshed->mDidDoc;
                mXrpc->setPDSFromSession(*mSession);

                if (successCb)
                    successCb();
            }
            else
            {
                const auto msg = QString("Session did(%1) does not match refreshed did(%2)").arg(
                    mSession->mDid, refreshed->mDid);
                qWarning() << msg;

                if (errorCb)
                    errorCb(ERROR_INVALID_SESSION, msg);
            }
        },
        failure(errorCb),
        refreshToken());
}

void Client::refreshSessionOAuth(const SuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->oauthRefreshToken(mSession->mRefreshJwt, {},
        [this, presence=getPresence(), successCb](QString accessToken, QString refreshToken){
            if (!presence)
                return;

            qDebug() << "Refreshed OAuth session:" << mSession->mDid;
            mSession->mAccessJwt = accessToken;
            mSession->mRefreshJwt = refreshToken;

            if (successCb)
                successCb();
        },
        errorCb);
}

void Client::getAccountInviteCodes(const GetAccountInviteCodesSuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->get("com.atproto.server.getAccountInviteCodes", {}, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getAccountInviteCodes reply:" << reply;
            try {
                auto output = ComATProtoServer::GetAccountInviteCodesOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getServiceAuth(const QString& aud, const std::optional<QDateTime>& expiry, const std::optional<QString>& lexiconMethod,
                    const GetServiceAuthSuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get serviceAuth:" << aud;
    Xrpc::NetworkThread::Params params{{"aud", aud}};

    if (expiry)
        params.append({"exp", QString::number(expiry->toSecsSinceEpoch())});

    addOptionalStringParam(params, "lxm", lexiconMethod);

    mXrpc->get("com.atproto.server.getServiceAuth", params, {},
        [successCb](ComATProtoServer::GetServiceAuthOutput::SharedPtr output){
            qDebug() << "getServiceAuth reply:" << output->mToken;
            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::requestEmailUpdate(const RequestEmailUpdateSuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->post("com.atproto.server.requestEmailUpdate", {}, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "requestEmailUpdate reply:" << reply;

            try {
                auto output = ComATProtoServer::RequestEmailUpdateOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::updateEmail(const QString& email, std::optional<bool> emailAuthFactor, const std::optional<QString>& token,
                 const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("email", email);
    XJsonObject::insertOptionalJsonValue(json, "emailAuthFactor", emailAuthFactor);
    XJsonObject::insertOptionalJsonValue(json, "token", token);

    mXrpc->post("com.atproto.server.updateEmail", QJsonDocument(json), {},
        [presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "updateEmail reply:" << reply;

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::requestPasswordReset(const QString& email, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("email", email);

    mXrpc->post("com.atproto.server.requestPasswordReset", QJsonDocument(json), {},
        [presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "requestPasswordReset reply:" << reply;

            if (successCb)
                successCb();
        },
        failure(errorCb));
}

void Client::resetPassword(const QString& password, const QString& token,
                   const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("token", token);
    json.insert("password", password);

    mXrpc->post("com.atproto.server.resetPassword", QJsonDocument(json), {},
        [presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "resetPassword reply:" << reply;

            if (successCb)
                successCb();
        },
        failure(errorCb));
}

void Client::requestEmailConfirmation(const SuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->post("com.atproto.server.requestEmailConfirmation", {}, {},
        [presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "requestEmailConfirmation reply:" << reply;

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::confirmEmail(const QString& email, const QString& token,
                  const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("token", token);
    json.insert("email", email);

    mXrpc->post("com.atproto.server.confirmEmail", QJsonDocument(json), {},
        [presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "confirmEmail reply:" << reply;

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::resolveHandle(const QString& handle,
                   const ResolveHandleSuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->get("com.atproto.identity.resolveHandle", {{"handle", handle}}, {},
        [successCb](ComATProtoIdentity::ResolveHandleOutput::SharedPtr output){
            qDebug() << "resolveHandle:" << output->mDid;

            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::getProfile(const QString& user, const GetProfileSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.actor.getProfile", {{"actor", user}}, httpHeaders,
        [successCb](AppBskyActor::ProfileViewDetailed::SharedPtr profile){
            qDebug() << "getProfile:" << profile->mDid;

            if (successCb)
                successCb(std::move(profile));
        },
        failure(errorCb),
        authToken());
}

void Client::getProfiles(const std::vector<QString>& users, const GetProfilesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Q_ASSERT(users.size() > 0);
    Q_ASSERT(users.size() <= MAX_IDS_GET_PROFILES);
    Xrpc::NetworkThread::Params params;

    for (const auto& user : users)
        params.append({"actors", user});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.actor.getProfiles", params, httpHeaders,
        [successCb](AppBskyActor::GetProfilesOutput::SharedPtr output){
            qDebug() << "getProfiles:" << output->mProfiles.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getPreferences(const UserPrefsSuccessCb& successCb, const ErrorCb& errorCb)
{
    // Do not proxy to AppView as preferences live on the PDS
    mXrpc->get("app.bsky.actor.getPreferences", {}, {},
        [successCb](AppBskyActor::GetPreferencesOutput::SharedPtr prefs){
            qDebug() << "getPreferences ok";

            if (successCb)
                successCb(UserPreferences(prefs->mPreferences));
        },
        failure(errorCb),
        authToken());
}

void Client::putPreferences(const UserPreferences& userPrefs,
                            const SuccessCb& successCb, const ErrorCb& errorCb)
{
    AppBskyActor::GetPreferencesOutput prefs;
    prefs.mPreferences = userPrefs.toPreferenceList();
    auto json = prefs.toJson();
    qDebug() << "PREFS:" << json;

    // Do not proxy to AppView as preferences live on the PDS
    mXrpc->post("app.bsky.actor.putPreferences", QJsonDocument(json), {},
        [successCb](const QJsonDocument& reply){
            qDebug() << "putPreferences:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::searchActors(const QString& q, std::optional<int> limit, const std::optional<QString>& cursor,
                  const SearchActorsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"q", q}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.actor.searchActors", params, httpHeaders,
        [successCb](AppBskyActor::SearchActorsOutput::SharedPtr output){
            qDebug() << "searchActors:" << output->mCursor;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::searchActorsTypeahead(const QString& q, std::optional<int> limit,
                                   const SearchActorsTypeaheadSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"q", q}};
    addOptionalIntParam(params, "limit", limit, 1, 100);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.actor.searchActorsTypeahead", params, httpHeaders,
        [successCb](AppBskyActor::SearchActorsTypeaheadOutput::SharedPtr output){
            qDebug() << "searchActorsTypeahead:" << output->mActors.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getSuggestions(std::optional<int> limit, const std::optional<QString>& cursor,
                            const QStringList& acceptLanguages,
                            const GetSuggestionsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLanguageHeader(httpHeaders, acceptLanguages);
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.actor.getSuggestions", params, httpHeaders,
        [successCb](AppBskyActor::GetSuggestionsOutput::SharedPtr output){
            qDebug() << "getSuggestions: ok";
            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::createBookmark(QString uri, QString cid, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("uri", uri);
    json.insert("cid", cid);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.bookmark.createBookmark", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Created bookmark reply:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::deleteBookmark(QString uri, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("uri", uri);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.bookmark.deleteBookmark", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Deleted bookmark reply:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getBookmarks(std::optional<int> limit, const std::optional<QString>& cursor,
                  const GetBookmarksSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.bookmark.getBookmarks", params, httpHeaders,
        [successCb](AppBskyBookmark::GetBookmarksOutput::SharedPtr output){
            qDebug() << "getBookmarks, cursor:" << output->mCursor.value_or("");
            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getSuggestedFollows(const QString& user, const QStringList& acceptLanguages,
                                 const GetSuggestedFollowsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", user}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLanguageHeader(httpHeaders, acceptLanguages);
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getSuggestedFollowsByActor", params, httpHeaders,
        [successCb](AppBskyActor::GetSuggestedFollowsByActor::SharedPtr output){
            qDebug() << "getSuggestedFOllows:" << output->mSuggestions.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getServices(const std::vector<QString>& dids, bool detailed,
                         const GetServicesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"detailed", boolValue(detailed)}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    for (const auto& did : dids)
        params.append({"dids", did});

    mXrpc->get("app.bsky.labeler.getServices", params, httpHeaders,
        [successCb](AppBskyLabeler::GetServicesOutput::SharedPtr output){
            qDebug() << "getServices: success";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getEmbedExternalView(const QString& url, const std::vector<QString> uris,
                          const GetEmbedExternalViewCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"url", url}};

    for (const auto& uri : uris)
        params.append({"uris", uri});

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.embed.getEmbedExternalView", params, httpHeaders,
        [successCb](AppBskyEmbed::GetEmbedExternalViewOutput::SharedPtr output){
            qDebug() << "getEmbedExternalView: success";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getAuthorFeed(const QString& user, std::optional<int> limit, const std::optional<QString>& cursor,
                           const std::optional<QString> filter, std::optional<bool> includePins,
                           const GetAuthorFeedSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", user}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "filter", filter);
    addOptionalBoolParam(params, "includePins", includePins);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getAuthorFeed", params, httpHeaders,
        [successCb](AppBskyFeed::OutputFeed::SharedPtr feed){
            qDebug() << "getAuthorFeed: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getActorLikes(const QString& user, std::optional<int> limit, const std::optional<QString>& cursor,
                           const GetActorLikesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", user}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);


    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getActorLikes", params, httpHeaders,
        [successCb](AppBskyFeed::OutputFeed::SharedPtr feed){
            qDebug() << "getActorLikes: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getTimeline(std::optional<int> limit, const std::optional<QString>& cursor,
                         const std::optional<QString>& since,
                         const GetTimelineSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "since", since);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getTimeline", params, httpHeaders,
        [successCb, errorCb](AppBskyFeed::OutputFeed::SharedPtr feed){
            qDebug() << "getTimeline succeeded";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getFeed(const QString& feed, std::optional<int> limit, const std::optional<QString>& cursor,
                     const QStringList& acceptLanguages,
                     const GetFeedSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"feed", feed}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLanguageHeader(httpHeaders, acceptLanguages);
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getFeed", params, httpHeaders,
        [successCb](AppBskyFeed::OutputFeed::SharedPtr feed){
            qDebug() << "getFeed: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getListFeed(const QString& list, std::optional<int> limit,
                         const std::optional<QString>& cursor, const std::optional<QString>& since,
                         const QStringList& acceptLanguages,
                         const GetFeedSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"list", list}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "since", since);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLanguageHeader(httpHeaders, acceptLanguages);
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getListFeed", params, httpHeaders,
        [successCb](AppBskyFeed::OutputFeed::SharedPtr feed){
            qDebug() << "getListFeed: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getFeedGenerator(const QString& feed,
                      const GetFeedGeneratorSuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get feed generator:" << feed;
    Xrpc::NetworkThread::Params params{{ "feed", feed }};

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getFeedGenerator", params, httpHeaders,
        [successCb](AppBskyFeed::GetFeedGeneratorOutput::SharedPtr feed){
            qDebug() << "getFeedGenerator:" << feed->mView->mDisplayName;

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getFeedGenerators(const std::vector<QString>& feeds,
                       const GetFeedGeneratorsSuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get feed generators";
    Xrpc::NetworkThread::Params params;

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    for (const auto& f : feeds)
    {
        qDebug() << f;
        params.append({"feeds", f});
    }

    mXrpc->get("app.bsky.feed.getFeedGenerators", params, httpHeaders,
        [successCb](AppBskyFeed::GetFeedGeneratorsOutput::SharedPtr feed){
            qDebug() << "getFeedGenerators: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getActorFeeds(const QString& user, std::optional<int> limit, const std::optional<QString>& cursor,
                           const GetActorFeedsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", user}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getActorFeeds", params, httpHeaders,
        [successCb](AppBskyFeed::GetActorFeedsOutput::SharedPtr output){
            qDebug() << "getActorFeeds: ok";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getPostThread(const QString& uri, std::optional<int> depth, std::optional<int> parentHeight,
                           const GetPostThreadSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"uri", uri}};
    addOptionalIntParam(params, "depth", depth, 0, 1000);
    addOptionalIntParam(params, "parentHeight", parentHeight, 0, 1000);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getPostThread", params, httpHeaders,
        [successCb](AppBskyFeed::PostThread::SharedPtr thread){
            qDebug() << "getPostThread OK";

            if (successCb)
                successCb(std::move(thread));
        },
        failure(errorCb),
        authToken());
}

void Client::getPostVersions(const QString& uri, const GetPostVersionsSuccessCb& successCb,
                             const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"uri", uri}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getPostVersions", params, httpHeaders,
        [successCb](AppBskyFeed::GetPostVersionsOutput::SharedPtr output){
            qDebug() << "getPostVersions OK:" << output->mUri;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getPosts(const std::vector<QString>& uris,
                      const GetPostsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Q_ASSERT(uris.size() > 0);
    Q_ASSERT(uris.size() <= MAX_URIS_GET_POSTS);
    Xrpc::NetworkThread::Params params;

    for (const auto& uri : uris)
        params.append({"uris", uri});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getPosts", params, httpHeaders,
        [successCb](AppBskyFeed::GetPostsOutput::SharedPtr output){
            qDebug() << "getPosts:" << output->mPosts.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getQuotes(const QString& uri, const std::optional<QString>& cid, std::optional<int> limit,
                       const std::optional<QString>& cursor, const std::optional<QString>& sort,
                       const GetQuotesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"uri", uri}};
    addOptionalStringParam(params, "cid", cid);
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "sort", sort);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getQuotes", params, httpHeaders,
        [successCb](AppBskyFeed::GetQuotesOutput::SharedPtr output){
            qDebug() << "getQuotes: ok";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::searchPosts(const QString& q, std::optional<int> limit, const std::optional<QString>& cursor,
                         const std::optional<QString>& sort, const std::optional<QString>& author,
                         const std::optional<QString>& mentions, const std::optional<QDateTime>& since,
                         const std::optional<QDateTime>& until, const std::optional<QString>& lang,
                         const SearchPostsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"q", q}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "sort", sort);
    addOptionalStringParam(params, "author", author);
    addOptionalStringParam(params, "mentions", mentions);
    addOptionalDateTimeParam(params, "since", since);
    addOptionalDateTimeParam(params, "until", until);
    addOptionalStringParam(params, "lang", lang); // The spec says "langs" is an array???

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.searchPosts", params, httpHeaders,
        [successCb](AppBskyFeed::SearchPostsOutput::SharedPtr output){
            qDebug() << "searchPosts:" << output->mPosts.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

Client::SearchParams& Client::SearchParams::setSort(const QString& sort)
{
    mParams.push_back({"sort", sort});
    return *this;
}

Client::SearchParams& Client::SearchParams::addAuthors(const QStringList& authors)
{
    addStringListParam(mParams, "authors", authors);
    return *this;
}

Client::SearchParams& Client::SearchParams::addMentions(const QStringList& mentions)
{
    addStringListParam(mParams, "mentions", mentions);
    return *this;
}

Client::SearchParams& Client::SearchParams::addDomains(const QStringList& domains)
{
    addStringListParam(mParams, "domains", domains);
    return *this;
}

Client::SearchParams& Client::SearchParams::addUrls(const QStringList& urls)
{
    addStringListParam(mParams, "urls", urls);
    return *this;
}

Client::SearchParams& Client::SearchParams::addEmbedAtUris(const QStringList& atUris)
{
    addStringListParam(mParams, "embeddedAtUris", atUris);
    return *this;
}

Client::SearchParams& Client::SearchParams::addHashtags(const QStringList& hashtags)
{
    addStringListParam(mParams, "hashtags", hashtags);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeAuthors(const QStringList& authors)
{
    addStringListParam(mParams, "excludeAuthors", authors);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeMentions(const QStringList& mentions)
{
    addStringListParam(mParams, "excludeMentions", mentions);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeDomains(const QStringList& domains)
{
    addStringListParam(mParams, "excludeDomains", domains);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeUrls(const QStringList& urls)
{
    addStringListParam(mParams, "excludeUrls", urls);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeEmbedAtUris(const QStringList& atUris)
{
    addStringListParam(mParams, "excludeEmbeddedAtUris", atUris);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeHashtags(const QStringList& hashtags)
{
    addStringListParam(mParams, "excludeHashtags", hashtags);
    return *this;
}

Client::SearchParams& Client::SearchParams::setSince(const QDateTime& since)
{
    mParams.append({"since", since.toUTC().toString(Qt::ISODateWithMs)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setUntil(const QDateTime& until)
{
    mParams.append({"until", until.toUTC().toString(Qt::ISODateWithMs)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setAllTime(bool allTime)
{
    mParams.append({"allTime", boolValue(allTime)});
    return *this;
}

Client::SearchParams& Client::SearchParams::addLanguages(const QStringList& languages)
{
    addStringListParam(mParams, "languages", languages);
    return *this;
}

Client::SearchParams& Client::SearchParams::addExcludeLanguages(const QStringList& languages)
{
    addStringListParam(mParams, "excludeLanguages", languages);
    return *this;
}

Client::SearchParams& Client::SearchParams::setHasMedia(bool hasMedia)
{
    mParams.append({"hasMedia", boolValue(hasMedia)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setHasVideo(bool hasVideo)
{
    mParams.append({"hasVideo", boolValue(hasVideo)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setReplyParentUri(const QString& uri)
{
    mParams.append({"replyParentUri", uri});
    return *this;
}

Client::SearchParams& Client::SearchParams::setThreadRootUri(const QString& uri)
{
    mParams.append({"threadRootUri", uri});
    return *this;
}

Client::SearchParams& Client::SearchParams::setExcludeReplies(bool excludeReplies)
{
    mParams.append({"excludeReplies", boolValue(excludeReplies)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setRepliesOnly(bool repliesOnly)
{
    mParams.append({"repliesOnly", boolValue(repliesOnly)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setFollowing(bool following)
{
    mParams.append({"following", boolValue(following)});
    return *this;
}

Client::SearchParams& Client::SearchParams::setQueryLanguage(const QString& language)
{
    mParams.append({"queryLanguage", language});
    return *this;
}

const Xrpc::NetworkThread::Params& Client::SearchParams::getParams() const
{
    return mParams;
}

void Client::searchPostsV2(const QString& query, std::optional<int> limit, const std::optional<QString>& cursor,
                   const SearchParams& searchParams,
                   const SearchPostsV2SuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"query", query}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    params.append(searchParams.getParams());

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.searchPostsV2", params, httpHeaders,
        [successCb](AppBskyFeed::SearchPostsV2Output::SharedPtr output){
            qDebug() << "searchPostsV2:" << output->mPosts.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getLikes(const QString& uri, std::optional<int> limit, const std::optional<QString>& cursor,
              const GetLikesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"uri", uri}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getLikes", params, httpHeaders,
        [successCb](AppBskyFeed::GetLikesOutput::SharedPtr likes){
            qDebug() << "getLikes:" << likes->mLikes.size();

            if (successCb)
                successCb(std::move(likes));
        },
        failure(errorCb),
        authToken());
}

void Client::getRepostedBy(const QString& uri, std::optional<int> limit, const std::optional<QString>& cursor,
                   const GetRepostedBySuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"uri", uri}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getRepostedBy", params, httpHeaders,
        [successCb](AppBskyFeed::GetRepostedByOutput::SharedPtr repostedBy){
            qDebug() << "getRepostedBy:" << repostedBy->mRepostedBy.size();

            if (successCb)
                successCb(std::move(repostedBy));
        },
        failure(errorCb),
        authToken());
}

void Client::sendInteractions(const std::optional<QString>& feedUri, const AppBskyFeed::Interaction::List& interactions,
                              const QString& feedDid, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    const auto jsonArray = XJsonObject::toJsonArray<AppBskyFeed::Interaction>(interactions);
    QJsonObject jsonObj;
    jsonObj.insert("interactions", jsonArray);
    XJsonObject::insertOptionalJsonValue(jsonObj, "feed", feedUri);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, feedDid, SERVICE_KEY_BSKY_FEEDGEN);

    mXrpc->post("app.bsky.feed.sendInteractions", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "sendInteractions:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getDrafts(std::optional<int> limit, const std::optional<QString>& cursor,
               const GetDraftsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.draft.getDrafts", params, httpHeaders,
        [successCb](AppBskyDraft::GetDraftsOutput::SharedPtr drafts){
            qDebug() << "getDrafts:" << drafts->mDrafts.size();

            if (successCb)
                successCb(drafts);
        },
        failure(errorCb),
        authToken());
}

void Client::createDraft(const AppBskyDraft::Draft::SharedPtr& draft,
                 const CreateDraftSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("draft", draft->toJson());

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.draft.createDraft", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Created draft:" << reply;

            try {
                auto output = AppBskyDraft::CreateDraftOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::deleteDraft(const QString& id, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("id", id);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.draft.deleteDraft", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Deleted draft reply:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::updateDraft(const AppBskyDraft::DraftWithId::SharedPtr& draft,
                 const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("draft", draft->toJson());

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.draft.updateDraft", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Updated draft reply:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getFollows(const QString& actor, std::optional<int> limit,
                        const std::optional<QString>& cursor, const std::optional<QString>& sort,
                        const GetFollowsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "sort", sort);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getFollows", params, httpHeaders,
        [successCb](AppBskyGraph::GetFollowsOutput::SharedPtr follows){
            qDebug() << "getFollows:" << follows->mFollows.size();

            if (successCb)
                successCb(std::move(follows));
        },
        failure(errorCb),
        authToken());
}

void Client::getFollowers(const QString& actor, std::optional<int> limit,
                          const std::optional<QString>& cursor, const std::optional<QString>& sort,
                          const GetFollowersSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalStringParam(params, "sort", sort);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getFollowers", params, httpHeaders,
        [successCb](AppBskyGraph::GetFollowersOutput::SharedPtr followers){
            qDebug() << "getFollowers:" << followers->mFollowers.size();

            if (successCb)
                successCb(std::move(followers));
        },
        failure(errorCb),
        authToken());
}

void Client::getKnownFollowers(const QString& actor, std::optional<int> limit, const std::optional<QString>& cursor,
                               const GetFollowersSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getKnownFollowers", params, httpHeaders,
        [successCb](AppBskyGraph::GetFollowersOutput::SharedPtr followers){
            qDebug() << "getKnownFollowers:" << followers->mFollowers.size();

            if (successCb)
                successCb(std::move(followers));
        },
        failure(errorCb),
        authToken());
}

void Client::getBlocks(std::optional<int> limit, const std::optional<QString>& cursor,
                       const GetBlocksSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getBlocks", params, httpHeaders,
        [successCb](AppBskyGraph::GetBlocksOutput::SharedPtr blocks){
            qDebug() << "getBlocks:" << blocks->mBlocks.size();

            if (successCb)
                successCb(std::move(blocks));
        },
        failure(errorCb),
        authToken());
}

void Client::getMutes(std::optional<int> limit, const std::optional<QString>& cursor,
                      const GetMutesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getMutes", params, httpHeaders,
        [successCb](AppBskyGraph::GetMutesOutput::SharedPtr mutes){
            qDebug() << "getMutes:" << mutes->mMutes.size();

            if (successCb)
                successCb(std::move(mutes));
        },
        failure(errorCb),
        authToken());
}

void Client::muteActor(const QString& actor, std::optional<bool> onlyReposts, std::optional<bool> onlyQuotePosts, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("actor", actor);

    if (onlyReposts)
        jsonObj.insert("onlyReposts", *onlyReposts);

    if (onlyQuotePosts)
        jsonObj.insert("onlyQuoteposts", *onlyQuotePosts);

    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.muteActor", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "muteActor:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::unmuteActor(const QString& actor, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("actor", actor);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.unmuteActor", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "unmuteActor:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::muteThread(const QString& root, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("root", root);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.muteThread", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "muteThread:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::unmuteThread(const QString& root, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("root", root);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.unmuteThread", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "unmuteThread:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getList(const QString& listUri, std::optional<int> limit, const std::optional<QString>& cursor,
                     const GetListSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"list", listUri}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getList", params, httpHeaders,
        [successCb](AppBskyGraph::GetListOutput::SharedPtr output){
            qDebug() << "getList:" << output->mList->mName;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getLists(const QString& actor, const std::vector<AppBskyGraph::ListPurpose>& purposes,
                      std::optional<int> limit, const std::optional<QString>& cursor,
                      const GetListsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    for (const auto& purpose : purposes)
        params.append({"purposes", AppBskyGraph::listPurposeToString(purpose)});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getLists", params, httpHeaders,
        [successCb](AppBskyGraph::GetListsOutput::SharedPtr output){
            qDebug() << "getLists:" << output->mLists.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getListsWithMembership(const QString& actor, const std::vector<AppBskyGraph::ListPurpose>& purposes,
                            std::optional<int> limit, const std::optional<QString>& cursor,
                            const GetListsWithMembershipSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    for (const auto& purpose : purposes)
        params.append({"purposes", AppBskyGraph::listPurposeToString(purpose)});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getListsWithMembership", params, httpHeaders,
        [successCb](AppBskyGraph::GetListsWithMembershipOutput::SharedPtr output){
            qDebug() << "getListsWithMembership:" << output->mListsWithMembership.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getListBlocks(std::optional<int> limit, const std::optional<QString>& cursor,
                           const GetListsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getListBlocks", params, httpHeaders,
        [successCb](AppBskyGraph::GetListsOutput::SharedPtr output){
            qDebug() << "getListBlocks:" << output->mLists.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getListMutes(std::optional<int> limit, const std::optional<QString>& cursor,
                          const GetListsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getListMutes", params, httpHeaders,
        [successCb](AppBskyGraph::GetListsOutput::SharedPtr output){
            qDebug() << "getListMutes:" << output->mLists.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getActorStarterPacks(const QString& actor, std::optional<int> limit, const std::optional<QString>& cursor,
                                  const GetStarterPacksSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getActorStarterPacks", params, httpHeaders,
        [successCb](AppBskyGraph::GetStarterPacksOutput::SharedPtr output){
            qDebug() << "getActorStarterPacks:" << output->mStarterPacks.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getStarterPacks(const std::vector<QString>& uris,
                             const GetStarterPacksSuccessCb& successCb, const ErrorCb& errorCb)
{
    Q_ASSERT(uris.size() > 0);
    Q_ASSERT(uris.size() <= MAX_URIS_GET_STARTER_PACKS);
    Xrpc::NetworkThread::Params params;

    for (const auto& uri : uris)
        params.append({"uris", uri});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getStarterPacks", params, httpHeaders,
        [successCb](AppBskyGraph::GetStarterPacksOutput::SharedPtr output){
            qDebug() << "getStarterPacks:" << output->mStarterPacks.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getStarterpacksWithMembership(const QString& actor,
                                   std::optional<int> limit, const std::optional<QString>& cursor,
                                   const GetStarterPacksWithMembershipSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"actor", actor}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getStarterPacksWithMembership", params, httpHeaders,
        [successCb](AppBskyGraph::GetStarterPacksWithMembershipOutput::SharedPtr output){
            qDebug() << "getStarterPacksWithMembership:" << output->mStarterPacksWithMembership.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getStarterPack(const QString& starterPack, const GetStarterPackSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.getStarterPack", {{"starterPack", starterPack}}, httpHeaders,
        [successCb](AppBskyGraph::GetStarterPackOutput::SharedPtr output){
            qDebug() << "getStarterPack:" << output->mStarterPack->mUri;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::searchStarterPacksV2(const QString& q, std::optional<int> limit, const std::optional<QString>& cursor,
                                  const SearchStaterPacksV2SuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"q", q}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.graph.searchStarterPacksV2", params, httpHeaders,
        [successCb](AppBskyGraph::SearchStarterPacksV2Output::SharedPtr output){
            qDebug() << "searchStarterPacksV2:" << output->mStarterPacks.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::muteActorList(const QString& listUri, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("list", listUri);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.muteActorList", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "muteActorList:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::unmuteActorList(const QString& listUri, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject jsonObj;
    jsonObj.insert("list", listUri);
    QJsonDocument json(jsonObj);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.graph.unmuteActorList", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "unmuteActorList:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getUnreadNotificationCount(const std::optional<QDateTime>& seenAt,
                                        const UnreadCountSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalDateTimeParam(params, "seenAt", seenAt);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.notification.getUnreadCount", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getUnreadCount:" << reply;
            try {
                auto unreadCount = XJsonObject(reply.object()).getRequiredInt("count");
                if (successCb)
                    successCb(unreadCount);
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::updateNotificationSeen(const QDateTime& dateTime,
                                    const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonDocument json;
    QJsonObject paramsJson;
    paramsJson.insert("seenAt", dateTime.toUTC().toString(Qt::ISODateWithMs));
    json.setObject(paramsJson);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.notification.updateSeen", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Updated notification seen:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::listNotifications(std::optional<int> limit, const std::optional<QString>& cursor,
                               const std::optional<QDateTime>& seenAt,
                               const std::vector<AppBskyNotification::NotificationReason> reasons,
                               const NotificationsSuccessCb& successCb, const ErrorCb& errorCb,
                               bool updateSeen)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);
    addOptionalDateTimeParam(params, "seenAt", seenAt);

    for (const auto reason : reasons)
    {
        const auto reasonString = AppBskyNotification::notificationReasonToString(reason);

        if (!reasonString.isEmpty())
            params.append({"reasons", reasonString});
    }

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    const auto now = QDateTime::currentDateTimeUtc();

    mXrpc->get("app.bsky.notification.listNotifications", params, httpHeaders,
        [this, presence=getPresence(), now, successCb, updateSeen](AppBskyNotification::ListNotificationsOutput::SharedPtr output){
            if (!presence)
                return;

            qDebug() << "List notifications:" << output->mNotifications.size();

            if (successCb)
                successCb(std::move(output));

            if (updateSeen)
                updateNotificationSeen(now, {}, {});
        },
        failure(errorCb),
        authToken());
}

void Client::getNotificationPreferences(const NotificationPreferencesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.notification.getPreferences", {}, httpHeaders,
        [successCb](AppBskyNotification::GetPreferencesOutput::SharedPtr output){
            qDebug() << "Get notification preferences:" << output->mPreferences->mJson;
            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::putNotificationPreferencesV2(const AppBskyNotification::Preferences& prefs,
                                  const NotificationPreferencesSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonDocument json;
    QJsonObject paramsJson;
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "follow", prefs.mFollow);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "like", prefs.mLike);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "likeViaRepost", prefs.mLikeViaRepost);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "mention", prefs.mMention);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "quote", prefs.mQuote);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "reply", prefs.mReply);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "repost", prefs.mRepost);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::FilterablePreference>(paramsJson, "repostViaRepost", prefs.mRepostViaRepost);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::Preference>(paramsJson, "starterpackJoined", prefs.mStarterpackJoined);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::Preference>(paramsJson, "subscribedPost", prefs.mSubscribedPost);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::Preference>(paramsJson, "unverified", prefs.mUnverified);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::Preference>(paramsJson, "verified", prefs.mVerified);
    json.setObject(paramsJson);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.notification.putPreferencesV2", json, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Put preferences V2 succeeded:" << reply;

            try {
                auto ouput = AppBskyNotification::GetPreferencesOutput::fromJson(reply.object());
                if (successCb)
                    successCb(std::move(ouput));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::listActivitySubscriptions(std::optional<int> limit, const std::optional<QString>& cursor,
                                       const ListActivitySubscriptionsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.notification.listActivitySubscriptions", params, httpHeaders,
        [successCb](AppBskyNotification::ListActivitySubscriptionsOutput::SharedPtr output){
            qDebug() << "listActivitySubscriptions succeeded:" << output->mSubscriptions.size();
            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::putActivitySubscription(const QString& subject, const AppBskyNotification::ActivitySubscription& subscription,
                             const ActivitySubscriptionSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonDocument json;
    QJsonObject paramsJson;
    paramsJson.insert("subject", subject);
    paramsJson.insert("activitySubscription", subscription.toJson());
    json.setObject(paramsJson);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.notification.putActivitySubscription", json, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Put activity subscription succeeded:" << reply;

            try {
                auto ouput = AppBskyNotification::SubjectActivitySubscription::fromJson(reply.object());
                if (successCb)
                    successCb(std::move(ouput));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::registerPushNotifications(const QString& serviceDid, const QString& token,
                               const QString& platform, const QString& appId,
                               const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonDocument json;
    QJsonObject paramsJson;
    paramsJson.insert("serviceDid", serviceDid);
    paramsJson.insert("token", token);
    paramsJson.insert("platform", platform);
    paramsJson.insert("appId", appId);
    json.setObject(paramsJson);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.notification.registerPush", json, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "registerPush succeeded:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getVideoJobStatus(const QString& jobId, const VideoJobStatusOutputCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"jobId", jobId}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.video.getJobStatus", params, httpHeaders,
        [successCb](AppBskyVideo::JobStatusOutput::SharedPtr output){
            qDebug() << "Get video job status:" << output->mJobStatus->mRawState;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getVideoUploadLimits(const GetVideoUploadLimitsCb& successCb, const ErrorCb& errorCb)
{
    getServiceAuth(mServiceDidVideo, {}, "app.bsky.video.getUploadLimits",
        [this, successCb, errorCb](auto output){
            getVideoUploadLimits(output->mToken, successCb, errorCb);
        },
        [errorCb](const QString& error, const QString& msg){
            if (errorCb)
                errorCb(error, msg);
        });
}

void Client::getVideoUploadLimits(const QString& serviceAuthToken, const GetVideoUploadLimitsCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.video.getUploadLimits", {}, httpHeaders,
        [successCb](AppBskyVideo::GetUploadLimitsOutput::SharedPtr output){
            qDebug() << "Get video upload limits:" << output->mCanUpload;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        serviceAuthToken, true);
}


void Client::getServiceAuthForVideoUpload(const ErrorCb& errorCb, std::function<void(const QString& token)> uploadFunc)
{
    QUrl url(mXrpc->getPDS());
    QString aud = "did:web:" + url.host();
    QDateTime expiry = QDateTime::currentDateTimeUtc().addSecs(30 * 60);

    getServiceAuth(aud, expiry, "com.atproto.repo.uploadBlob",
        [presence=getPresence(), errorCb, uploadFunc](auto output){
            if (presence)
                uploadFunc(output->mToken);
        },
        errorCb);
}

void Client::uploadVideo(std::shared_ptr<QIODevice> blob, const VideoUploadOutputCb& successCb, const ErrorCb& errorCb)
{
    auto uploadFunc = [this, blob, successCb, errorCb](const QString& token){
        uploadVideo(blob, token, successCb, errorCb);
    };

    getServiceAuthForVideoUpload(errorCb, uploadFunc);
}

void Client::uploadVideo(std::shared_ptr<QIODevice> blob, const QString& serviceAuthToken, const VideoUploadOutputCb& successCb, const ErrorCb& errorCb)
{
    const QString name = QUuid::createUuid().toString(QUuid::WithoutBraces);
    qDebug() << "Upload video:" << name << "size:" << blob->size();
    Xrpc::NetworkThread::Params params{{"did", mSession->mDid},
                                       {"name", QString("%1.mp4").arg(name)}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.video.uploadVideo", params, blob, "video/mp4", httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Upload video:" << reply;

            try {
                // According to the spec the reply should be an object with jobStatus field.
                // But it seems we get a JobStatus itself...
                auto ouput = AppBskyVideo::JobStatus::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(ouput));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        [this, presence=getPresence(), successCb, errorCb](const QString& err, const QJsonDocument& reply){
            if (!presence)
                return;

            try {
                auto jobStatus = AppBskyVideo::JobStatus::fromJson(reply.object());

                // If the video is already uploaded, we get an error. The error gives
                // this job id, but not the blob. We can get the blob by getting the
                // job status for the job id.
                if (jobStatus->mState == AppBskyVideo::JobStatusState::JOB_STATE_COMPLETED &&
                    jobStatus->mError == ATProtoErrorMsg::ALREADY_EXISTS)
                {
                    qDebug() << "Video already exists:" << jobStatus->mJobId;

                    getVideoJobStatus(jobStatus->mJobId,
                        [successCb](const auto& jobStatusOutput){
                            if (successCb)
                                successCb(jobStatusOutput->mJobStatus);
                        },
                        [errorCb](const QString& error, const QString& message){
                            qWarning() << error << " - " << message;
                            if (errorCb)
                                errorCb(error, message);
                        });
                }
                else
                {
                    requestFailed(err, reply, errorCb);
                }
            } catch (InvalidJsonException& e) {
                qWarning() << e.msg();
                requestFailed(err, reply, errorCb);
            }
        },
        serviceAuthToken, true);
}

void Client::videoStartUpload(qint64 sizeBytes, const QString& mimeType,
                      const std::optional<QString>& name, std::optional<int> durationMs,
                      std::optional<int> width, std::optional<int> height,
                      const VideoStartUploadOputCb& successCb, const ErrorCb& errorCb)
{
    auto uploadFunc = [this, sizeBytes, mimeType, name, durationMs, width, height, successCb, errorCb]
        (const QString& token){
            videoStartUpload(token, sizeBytes, mimeType, name, durationMs, width, height, successCb, errorCb);
        };

    getServiceAuthForVideoUpload(errorCb, uploadFunc);
}

void Client::videoStartUpload(const QString& serviceAuthToken,
                      qint64 sizeBytes, const QString& mimeType,
                      const std::optional<QString>& name, std::optional<int> durationMs,
                      std::optional<int> width, std::optional<int> height,
                      const VideoStartUploadOputCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("sizeBytes", sizeBytes);
    json.insert("mimeType", mimeType);
    XJsonObject::insertOptionalJsonValue(json, "name", name);
    XJsonObject::insertOptionalJsonValue(json, "durationMs", durationMs);
    XJsonObject::insertOptionalJsonValue(json, "width", width);
    XJsonObject::insertOptionalJsonValue(json, "height", height);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("app.bsky.video.startUpload", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), serviceAuthToken, successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Upload started:" << reply;

            try {
                auto output = AppBskyVideo::StartUploadOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output), serviceAuthToken);
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        serviceAuthToken, true);
}

void Client::videoUploadPart(std::shared_ptr<QIODevice> blob,
                             const QString& serviceAuthToken, const QString& jobId, int partNumber,
                             const VideoUploadPartOutputCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Upload part:" << partNumber << "jobId:" << jobId << "size:" << blob->size();
    Xrpc::NetworkThread::Params params{{"jobId", jobId},
                                       {"partNumber", QString::number(partNumber)}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.video.uploadPart", params, blob, "application/octet-stream", httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Upload part:" << reply;

            try {
                auto output = AppBskyVideo::UploadPartOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        serviceAuthToken, true);
}

void Client::videoFinishUpload(const QString& serviceAuthToken, const QString& jobId,
                               const VideoFinishUploadOutputCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Finish upload:" << jobId;
    QJsonObject json;
    json.insert("jobId", jobId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.video.finishUpload", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Upload finished:" << reply;

            try {
                auto output = AppBskyVideo::FinishUploadOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        serviceAuthToken, true);
}

void Client::videoAbortUpload(const QString& serviceAuthToken, const QString& jobId,
                               const VideoAbortUploadOutputCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Abort upload:" << jobId;
    QJsonObject json;
    json.insert("jobId", jobId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->post("app.bsky.video.abortUpload", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Upload aborted:" << reply;

            try {
                auto output = AppBskyVideo::AbortUploadOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        serviceAuthToken, true);
}

void Client::uploadBlob(const QByteArray& blob, const QString& mimeType,
                        const UploadBlobSuccessCb& successCb, const ErrorCb& errorCb)
{
    mXrpc->post("com.atproto.repo.uploadBlob", {}, blob, mimeType, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){\
            if (!presence)
                return;

            qDebug() << "Upload blob:" << reply;

            try {
                auto ouput = ComATProtoRepo::UploadBlobOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(ouput->mBlob));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getBlob(const QString& did, const QString& cid,
                     const GetBlobSuccessCb& successCb, const ErrorCb& errorCb)
{
    auto continueFunc = [this, cid, successCb]
        (const QString& did, const ErrorCb& errorCb, const QString& pds){
            getBlobContinue(did, cid, successCb, errorCb, pds);
        };

    resolvePds(did, errorCb, continueFunc);
}

void Client::getBlobContinue(const QString& did, const QString& cid,
                             const GetBlobSuccessCb& successCb, const ErrorCb& errorCb,
                             const QString& pds)
{
    Xrpc::NetworkThread::Params params{{"did", did}, {"cid", cid}};

    mXrpc->get("com.atproto.sync.getBlob", params, {},
        [successCb](const QByteArray& bytes, const QString& contentType){
            qDebug() <<"Got blob:" << bytes.size() << "bytes" << "content:" << contentType;

            if (successCb)
                successCb(bytes, contentType);
        },
        failureInvalidatePds(did, errorCb),
        {}, false,
        pds);
}

void Client::getRecord(const QString& repo, const QString& collection,
                       const QString& rkey, const std::optional<QString>& cid,
                       const GetRecordSuccessCb& successCb, const ErrorCb& errorCb)
{
    auto continueFunc = [this, collection, rkey, cid, successCb]
        (const QString& repo, const ErrorCb& errorCb, const QString& pds){
            getRecordContinue(repo, collection, rkey, cid, successCb, errorCb, pds);
        };

    resolvePds(repo, errorCb, continueFunc);
}

void Client::getRecordContinue(const QString& repo, const QString& collection,
                               const QString& rkey, const std::optional<QString>& cid,
                               const GetRecordSuccessCb& successCb, const ErrorCb& errorCb,
                               const QString& pds)
{
    Xrpc::NetworkThread::Params params{{"repo", repo}, {"collection", collection}, {"rkey", rkey}};
    addOptionalStringParam(params, "cid", cid);

    mXrpc->get("com.atproto.repo.getRecord", params, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() <<"Got record:" << reply;

            try {
                auto record = ComATProtoRepo::Record::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(record));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failureInvalidatePds(repo, errorCb),
        {}, false,
        pds);
}

void Client::listRecords(const QString& repo, const QString& collection,
                         std::optional<int> limit, const std::optional<QString>& cursor,
                         const ListRecordsSuccessCb& successCb, const ErrorCb& errorCb)
{
    // listRecprds requests must be sent to the PDS that hosts the repo
    auto continueFunc = [this, collection, limit, cursor, successCb]
        (const QString& repo, const ErrorCb& errorCb, const QString& pds){
            listRecordsContinue(repo, collection, limit, cursor, successCb, errorCb, pds);
        };

    resolvePds(repo, errorCb, continueFunc);
}

void Client::listRecordsContinue(const QString& repo, const QString& collection,
                                 std::optional<int> limit, const std::optional<QString>& cursor,
                                 const ListRecordsSuccessCb& successCb, const ErrorCb& errorCb,
                                 const QString& pds)
{
    Xrpc::NetworkThread::Params params{{"repo", repo}, {"collection", collection}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    mXrpc->get("com.atproto.repo.listRecords", params, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() <<"Got records:" << reply;

            try {
                auto record = ComATProtoRepo::ListRecordsOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(record));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failureInvalidatePds(repo, errorCb),
        {}, false,
        pds);
}

void Client::createRecord(const QString& repo, const QString& collection, const QString& rkey,
                          const QJsonObject& record, std::optional<bool> validate,
                          const CreateRecordSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject root;
    root.insert("repo", repo);
    root.insert("collection", collection);
    root.insert("record", record);
    XJsonObject::insertOptionalJsonValue(root, "validate", validate);

    if (!rkey.isEmpty())
        root.insert("rkey", rkey);

    QJsonDocument json(root);

    qDebug() << "Create record:" << json;

    mXrpc->post("com.atproto.repo.createRecord", json, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Created record:" << reply;

            try {
                auto recordRef = ComATProtoRepo::StrongRef::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(recordRef));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::putRecord(const QString& repo, const QString& collection, const QString& rkey,
                       const QJsonObject& record, std::optional<bool> validate,
                       const PutRecordSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject root;
    root.insert("repo", repo);
    root.insert("collection", collection);
    root.insert("record", record);
    root.insert("rkey", rkey);
    XJsonObject::insertOptionalJsonValue(root, "validate", validate);

    QJsonDocument json(root);

    qDebug() << "Put record:" << json;

    mXrpc->post("com.atproto.repo.putRecord", json, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Put record ok:" << reply;

            try {
                auto recordRef = ComATProtoRepo::StrongRef::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(recordRef));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::deleteRecord(const QString& repo, const QString& collection, const QString& rkey,
                          const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonDocument jsonDoc;
    QJsonObject json;
    json.insert("repo", repo);
    json.insert("collection", collection);
    json.insert("rkey", rkey);
    jsonDoc.setObject(json);

    qDebug() << "Delete record:" << jsonDoc;

    mXrpc->post("com.atproto.repo.deleteRecord", jsonDoc, {},
        [successCb](const QJsonDocument& reply){
            qDebug() << "Deleted record:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::applyWrites(const QString& repo, const ComATProtoRepo::ApplyWritesList& writes,
                         std::optional<bool> validate,
                         const ApplyWritesSuccesCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("repo", repo);
    XJsonObject::insertOptionalJsonValue(json, "validate", validate);
    QJsonArray writesArray;

    for (const auto& write : writes)
    {
        QJsonObject writeJson;
        std::visit([&writeJson](auto&& x){ writeJson = x->toJson(); }, write);
        writesArray.push_back(writeJson);
    }

    json.insert("writes", writesArray);

    QJsonDocument jsonDoc;
    jsonDoc.setObject(json);
    qDebug() << "Apply writes:" << jsonDoc;

    mXrpc->post("com.atproto.repo.applyWrites", jsonDoc, {},
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Apply writes:" << reply;

            try {
                auto output = ComATProtoRepo::ApplyWritesOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

static void insertOptionalModTool(QJsonObject& json, const std::optional<QString> modToolName)
{
    if (modToolName)
    {
        ComATProtoModeration::ModTool modTool;
        modTool.mName = *modToolName;
        json.insert("modTool", modTool.toJson());
    }
}

void Client::reportAuthor(const QString& did, ComATProtoModeration::ReasonType reasonType,
                          const QString& reason, const std::optional<QString>& labelerDid,
                          const std::optional<QString>& modToolName,
                          const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("reasonType", ComATProtoModeration::reasonTypeToString(reasonType));

    if (!reason.isEmpty())
        json.insert("reason", reason);

    ComATProtoAdmin::RepoRef repoRef;
    repoRef.mDid = did;
    json.insert("subject", repoRef.toJson());

    insertOptionalModTool(json, modToolName);
    QJsonDocument jsonDoc;
    jsonDoc.setObject(json);

    Xrpc::NetworkThread::Params httpHeaders;

    if (labelerDid)
        addAtprotoProxyHeader(httpHeaders, *labelerDid, SERVICE_KEY_ATPROTO_LABELER);

    qDebug() << "Report author:" << jsonDoc;
    qDebug() << "HTTP headers:" << httpHeaders;

    mXrpc->post("com.atproto.moderation.createReport", jsonDoc, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() <<"Reported author:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::reportRecord(const QString& uri, const QString& cid,
                          ComATProtoModeration::ReasonType reasonType,
                          const QString& reason, const std::optional<QString>& labelerDid,
                          const std::optional<QString>& modToolName,
                          const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("reasonType", ComATProtoModeration::reasonTypeToString(reasonType));

    if (!reason.isEmpty())
        json.insert("reason", reason);

    ComATProtoRepo::StrongRef ref;
    ref.mUri = uri;
    ref.mCid = cid;
    json.insert("subject", ref.toJson());

    insertOptionalModTool(json, modToolName);
    QJsonDocument jsonDoc;
    jsonDoc.setObject(json);

    Xrpc::NetworkThread::Params httpHeaders;

    if (labelerDid)
        addAtprotoProxyHeader(httpHeaders, *labelerDid, SERVICE_KEY_ATPROTO_LABELER);

    qDebug() << "Report record:" << jsonDoc;
    qDebug() << "HTTP headers:" << httpHeaders;

    mXrpc->post("com.atproto.moderation.createReport", jsonDoc, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() <<"Reported record:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::reportDirectMessage(const QString& did, const QString& convoId, const QString& messageId,
                                 ComATProtoModeration::ReasonType reasonType, const QString& reason,
                                 const std::optional<QString>& modToolName,
                                 const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("reasonType", ComATProtoModeration::reasonTypeToString(reasonType));

    if (!reason.isEmpty())
        json.insert("reason", reason);

    // Note: the lexicon for com.atproto.moderation.createReport only specifies
    // com.atproto.admin.defs#repoRef and com.atproto.repo.strongRef as subject, but the
    // union is open to accept this message ref.
    ChatBskyConvo::MessageRef ref;
    ref.mDid = did;
    ref.mConvoId = convoId;
    ref.mMessageId = messageId;
    json.insert("subject", ref.toJson());
    insertOptionalModTool(json, modToolName);
    QJsonDocument jsonDoc(json);

    qDebug() << "Report direct message:" << jsonDoc;

    mXrpc->post("com.atproto.moderation.createReport", jsonDoc, {},
        [successCb](const QJsonDocument& reply){
            qDebug() <<"Reported direct message:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::reportChatConvo(const QString& did, const QString& convoId,
                             ComATProtoModeration::ReasonType reasonType, const QString& reason,
                             const std::optional<QString>& modToolName,
                             const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("reasonType", ComATProtoModeration::reasonTypeToString(reasonType));

    if (!reason.isEmpty())
        json.insert("reason", reason);

    // Note: the lexicon for com.atproto.moderation.createReport only specifies
    // com.atproto.admin.defs#repoRef and com.atproto.repo.strongRef as subject, but the
    // union is open to accept this convo ref.
    ChatBskyConvo::ConvoRef ref;
    ref.mDid = did;
    ref.mConvoId = convoId;
    json.insert("subject", ref.toJson());
    insertOptionalModTool(json, modToolName);
    QJsonDocument jsonDoc(json);

    qDebug() << "Report chat convo:" << jsonDoc;

    mXrpc->post("com.atproto.moderation.createReport", jsonDoc, {},
                [successCb](const QJsonDocument& reply){
                    qDebug() <<"Reported chat convo:" << reply;
                    if (successCb)
                        successCb();
                },
                failure(errorCb),
                authToken());
}

void Client::getPopularFeedGenerators(const std::optional<QString>& q, std::optional<int> limit,
                              const std::optional<QString>& cursor,
                              const GetPopularFeedGeneratorsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalStringParam(params, "query", q);
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.unspecced.getPopularFeedGenerators", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getPopularFeedGenerators:" << reply;

            try {
                auto output = AppBskyUnspecced::GetPopularFeedGeneratorsOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getSuggestedFeeds(std::optional<int> limit, const std::optional<QString>& cursor,
                       const GetFeedGeneratorsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.feed.getSuggestedFeeds", params, httpHeaders,
        [successCb](AppBskyFeed::GetFeedGeneratorsOutput::SharedPtr feed){
            qDebug() << "getSuggestedFeeds: ok";

            if (successCb)
                successCb(std::move(feed));
        },
        failure(errorCb),
        authToken());
}

void Client::getSuggestedStarterPacks(std::optional<int> limit,
                              const GetSuggestedStarterPacksCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 25);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.unspecced.getSuggestedStarterPacks", params, httpHeaders,
        [successCb](AppBskyUnspecced::GetSuggestedStarterPacksOutput::SharedPtr output){
            qDebug() << "getSuggestedStarterPacks: ok";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getTrends(std::optional<int> limit, const GetTrendsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 25);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceAppView);

    mXrpc->get("app.bsky.unspecced.getTrends", params, httpHeaders,
        [successCb, errorCb](AppBskyUnspecced::GetTrendsOutput::SharedPtr output){
            qDebug() << "getTrends:" << output->mTrends.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::acceptConvo(const QString& convoId,
                         const AcceptConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.acceptConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "acceptConvo:" << reply;

            try {
                auto output = ChatBskyConvo::AcceptConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::deleteMessageForSelf(const QString& convoId, const QString& messageId,
                          const DeleteMessageSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("messageId", messageId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.deleteMessageForSelf", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() <<"Delete message for self:" << reply;

            try {
                auto output = ChatBskyConvo::DeletedMessageView::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getConvo(const QString& convoId,
                      const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"convoId", convoId}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getConvo", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getConvo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getConvoForMembers(const std::vector<QString>& members,
                                const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    Q_ASSERT(members.size() > 0);
    Q_ASSERT(members.size() <= MAX_CONVO_MEMBERS);
    Xrpc::NetworkThread::Params params;

    for (const auto& member : members)
        params.append({"members", member});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getConvoForMembers", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getConvo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getConvoMembers(const QString& convoId, std::optional<int> limit,
                     const std::optional<QString>& cursor,
                     const GetConvoMembersSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{ "convoId", convoId }};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getConvoMembers", params, httpHeaders,
        [successCb](ChatBskyConvo::GetConvoMembersOutput::SharedPtr output){
            qDebug() << "Members:" << output->mMembers.size();

            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::getConvoAvailability(const std::vector<QString>& members,
                                  const ConvoAvailabilitySuccessCb& successCb, const ErrorCb& errorCb)
{
    Q_ASSERT(members.size() > 0);
    Q_ASSERT(members.size() <= MAX_CONVO_MEMBERS);
    Xrpc::NetworkThread::Params params;

    for (const auto& member : members)
        params.append({"members", member});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getConvoAvailability", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getConvo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoAvailabilityOuput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getConvoLog(const std::optional<QString>& cursor,
                         const ConvoLogSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getLog", params, httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "getConvoLog:" << reply;

            try {
                auto output = ChatBskyConvo::LogOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getMessages(const QString& convoId, std::optional<int> limit,
                         const std::optional<QString>& cursor,
                         const GetMessagesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"convoId", convoId}};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getMessages", params, httpHeaders,
        [successCb](ChatBskyConvo::GetMessagesOutput::SharedPtr output){
            qDebug() << "getMessages:" << output->mMessages.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::getConvoUnreadCounts(bool includeGroupChats,
                          const ConvoUnreadCountsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{"includeGroupChats", boolValue(includeGroupChats)}};

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.getUnreadCounts", params, httpHeaders,
        [successCb](ChatBskyConvo::ConvoUnreadCountsOutput::SharedPtr output){
            qDebug() << "Convo unread:" << output->mUnreadAcceptedConvos << "request:" << output->mUnreadRequestConvos;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::leaveConvo(const QString& convoId,
                        const LeaveConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.leaveConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() <<"Leave convo:" << reply;

            try {
                auto output = ChatBskyConvo::LeaveConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::listConvos(std::optional<int> limit, bool onlyUnread,
                        std::optional<ChatBskyConvo::ConvoStatus> status,
                        std::optional<ChatBskyConvo::ConvoKind> kind,
                        std::optional<ChatBskyConvo::ConvoLockStatus> lockStatus,
                        const std::optional<QString>& cursor,
                        const ConvoListSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    if (onlyUnread)
        params.append(QPair<QString, QString>{"readState", "unread"});

    if (status)
        params.append(QPair<QString, QString>{"status", ChatBskyConvo::convoStatusToString(*status)});

    if (kind)
        params.append(QPair<QString, QString>{"kind", ChatBskyConvo::convoKindToString(*kind)});

    if (lockStatus)
        params.append(QPair<QString, QString>{"lockStatus", ChatBskyConvo::convoLockStatusToString(*lockStatus)});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.listConvos", params, httpHeaders,
        [successCb](ChatBskyConvo::ConvoListOutput::SharedPtr output){
            qDebug() << "List convos: ok";

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::listConvoRequests(std::optional<int> limit, const std::optional<QString>& cursor,
                       const ConvoRequestListSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.convo.listConvoRequests", params, httpHeaders,
        [successCb](ChatBskyConvo::ConvoRequestListOutput::SharedPtr output){
            qDebug() << "List convo requests:" << output->mRequests.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::lockConvo(const QString& convoId,
                       const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.lockConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Lock convo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::muteConvo(const QString& convoId,
                       const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.muteConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Mute convo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::sendMessage(const QString& convoId, const ChatBskyConvo::MessageInput& message,
                         const MessageSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("message", message.toJson());

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.sendMessage", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() <<"Send message:" << reply;

            try {
                auto output = ChatBskyConvo::MessageView::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::unlockConvo(const QString& convoId,
                         const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.unlockConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Unlock convo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::unmuteConvo(const QString& convoId,
                         const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.unmuteConvo", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Unmute convo:" << reply;

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::updateRead(const QString& convoId, const std::optional<QString>& messageId,
                        const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    XJsonObject::insertOptionalJsonValue(json, "messageId", messageId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.updateRead", QJsonDocument(json), httpHeaders,
        [successCb](ChatBskyConvo::ConvoOutput::SharedPtr output){
            qDebug() << "Update read:" << output->mConvo->mId;

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::updateAllRead(std::optional<ChatBskyConvo::ConvoStatus> status,
                           const UpdateAllReadSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;

    if (status)
        json.insert("status", ChatBskyConvo::convoStatusToString(*status));

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.updateAllRead", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Update all read:" << reply;

            try {
                auto output = ChatBskyConvo::UpdateAllReadOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::addReaction(const QString& convoId, const QString& messageId, const QString& value,
                 const ReactionSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("messageId", messageId);
    json.insert("value", value);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.addReaction", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Add reaction:" << reply;

            try {
                auto output = ChatBskyConvo::MessageOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::removeReaction(const QString& convoId, const QString& messageId, const QString& value,
                 const ReactionSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("messageId", messageId);
    json.insert("value", value);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.convo.removeReaction", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Remove reaction:" << reply;

            try {
                auto output = ChatBskyConvo::MessageOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::addMembers(const QString& convoId, const std::vector<QString>& members,
                        const AddMembersSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("members", XJsonObject::toJsonArray(members));

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.addMembers", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Added members";

            try {
                auto output = ChatBskyGroup::AddMembersOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::approveJoinRequest(const QString& convoId, const QString& member,
                        const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("member", member);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.approveJoinRequest", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Approved join request";

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::createGroup(const std::vector<QString>& members, const QString& name,
                         const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("name", name);
    json.insert("members", XJsonObject::toJsonArray(members));

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.createGroup", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Created group";

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::createJoinLink(const QString& convoId, bool requireApproval, ChatBskyGroup::JoinRule joinRule,
                            const JoinLinkSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("requireApproval", requireApproval);
    json.insert("joinRule", ChatBskyGroup::joinRuleToString(joinRule));

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.createJoinLink", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Created join link";

            try {
                auto output = ChatBskyGroup::JoinLinkOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::disableJoinLink(const QString& convoId,
                             const JoinLinkSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.disableJoinLink", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Disabled join link";

            try {
                auto output = ChatBskyGroup::JoinLinkOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::editGroup(const QString& convoId, const QString& name,
                       const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("name", name);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.editGroup", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Created group";

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::editJoinLink(const QString& convoId, std::optional<bool> requireApproval,
                          std::optional<ChatBskyGroup::JoinRule> joinRule,
                          const JoinLinkSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    if (requireApproval)
        json.insert("requireApproval", *requireApproval);

    if (joinRule)
        json.insert("joinRule", ChatBskyGroup::joinRuleToString(*joinRule));

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.editJoinLink", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Edited join link";

            try {
                auto output = ChatBskyGroup::JoinLinkOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::enableJoinLink(const QString& convoId,
                            const JoinLinkSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.enableJoinLink", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Enabled join link";

            try {
                auto output = ChatBskyGroup::JoinLinkOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::getJoinLinkPreviews(const std::vector<QString>& codes,
                                 const JoinLinkPreviewsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;

    for (const auto& code : codes)
        params.append({"codes", code});

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.group.getJoinLinkPreviews", params, httpHeaders,
        [successCb](ChatBskyGroup::JoinLinkPreviewsOutput::SharedPtr output){
            qDebug() << "Get join link previews:" << output->mJoinLinkPreviews.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::listJoinRequests(const QString& convoId, std::optional<int> limit, const std::optional<QString>& cursor,
                              const JoinRequestsSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{ "convoId", convoId }};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.group.listJoinRequests", params, httpHeaders,
        [successCb](ChatBskyGroup::JoinRequestsOutput::SharedPtr output){
            qDebug() << "List join requests:" << output->mRequests.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::listMutualGroups(const QString& subject, std::optional<int> limit, const std::optional<QString>& cursor,
                              const ConvoListSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{ "subject", subject }};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.group.listMutualGroups", params, httpHeaders,
        [successCb](ChatBskyConvo::ConvoListOutput::SharedPtr output){
            qDebug() << "List mutual groups:" << output->mConvos.size();

            if (successCb)
                successCb(std::move(output));
        },
        failure(errorCb),
        authToken());
}

void Client::rejectJoinRequest(const QString& convoId, const QString& member,
                               const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("member", member);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.rejectJoinRequest", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument&){
            qDebug() << "Rejected join request";

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::removeMembers(const QString& convoId, const std::vector<QString>& members,
                           const ConvoSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);
    json.insert("members", XJsonObject::toJsonArray(members));

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.removeMembers", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Removed members";

            try {
                auto output = ChatBskyConvo::ConvoOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::requestJoin(const QString& code,
                         const RequestJoinSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("code", code);

    Xrpc::NetworkThread::Params httpHeaders;
    addAcceptLabelersHeader(httpHeaders);
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.requestJoin", QJsonDocument(json), httpHeaders,
        [this, presence=getPresence(), successCb, errorCb](const QJsonDocument& reply){
            if (!presence)
                return;

            qDebug() << "Requested join";

            try {
                auto output = ChatBskyGroup::RequestJoinOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::updateJoinRequestsRead(const QString& convoId,
                                    const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.updateJoinRequestsRead", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument&){
            qDebug() << "Updated join requests read";

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::withdrawJoinRequest(const QString& convoId,
                                 const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("convoId", convoId);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.group.withdrawJoinRequest", QJsonDocument(json), httpHeaders,
        [successCb](const QJsonDocument&){
            qDebug() << "Updated join requests read";

            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::getChatNotificationPreferences(const ChatNotificationPreferencesSuccessCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->get("chat.bsky.notification.getPreferences", {}, httpHeaders,
        [successCb](ChatBskyNotification::GetPreferencesOutput::SharedPtr output){
            qDebug() << "getChatPreferences ok";

            if (successCb)
                successCb(output);
        },
        failure(errorCb),
        authToken());
}

void Client::putChatNotificationPreferences(const ChatBskyNotification::ChatPreference::SharedPtr& chat,
                        const ChatBskyNotification::ChatPreference::SharedPtr& chatRequest,
                        const ChatNotificationPreferencesSuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;

    if (chat)
        json.insert("chat", chat->toJson());
    if (chatRequest)
        json.insert("chatRequest", chatRequest->toJson());

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceChat);

    mXrpc->post("chat.bsky.notification.putPreferences", QJsonDocument(json), httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "putPreferences ok";

            try {
                auto output = ChatBskyNotification::GetPreferencesOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            } catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxListReports(const std::optional<QString>& filter, const std::optional<QString>& sortField,
                           const std::optional<QString>& sortDirection, std::optional<int> limit,
                           const std::optional<QString>& cursor,
                           const OzoneInboxReportsCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalStringParam(params, "filter", filter);
    addOptionalStringParam(params, "sortField", sortField);
    addOptionalStringParam(params, "sortDirection", sortDirection);
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.listReports", params, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneInboxListReports ok";

            try {
                auto output = ToolsOzoneInbox::ListReportsOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxGetReport(int id, const OzoneInboxGetReportCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{ "id", QString::number(id) }};

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.getReport", params, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneGetReport ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::GetReportOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxUpdateSeen(const std::vector<QString>& sections, const std::optional<QDateTime>& seenAt,
                                  const SuccessCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("sections", XJsonObject::toJsonArray(sections));
    XJsonObject::insertOptionalDateTime(json, "seenAt", seenAt);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->post("tools.ozone.inbox.updateSeen", QJsonDocument{json}, httpHeaders,
        [successCb](const QJsonDocument& reply){
            qDebug() << "Updated ozone inbox seen:" << reply;
            if (successCb)
                successCb();
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxListActionedSubjects(
    const std::optional<QString>& filter, const std::optional<QString>& sortField,
    const std::optional<QString>& sortDirection, std::optional<int> limit,
    const std::optional<QString>& cursor,
    const OzoneInboxActionedSubjectsCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params;
    addOptionalStringParam(params, "filter", filter);
    addOptionalStringParam(params, "sortField", sortField);
    addOptionalStringParam(params, "sortDirection", sortDirection);
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.listActionedSubjects", params, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneInboxListActionedSubjects ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::ListActionedSubjectsOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxGetActionedSubject(QString subject, std::optional<int> limit,
                                          const std::optional<QString>& cursor,
                                          const OzoneInboxGetActionedSubjectCb& successCb,
                                          const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params params{{ "subject", subject }};
    addOptionalIntParam(params, "limit", limit, 1, 100);
    addOptionalStringParam(params, "cursor", cursor);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.getActionedSubject", params, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneInboxGetActionedSubject ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::SubjectViewDetail::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxAppealActionedSubject(
    const ToolsOzoneInbox::AppealSubjectType& subject,
    const std::optional<ToolsOzoneInbox::AppealActionType>& action,
    const std::optional<QString>& reason, const std::optional<QString>& modToolName,
    const OzoneInboxSubjectCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    json.insert("subject", std::visit([](auto&& ref){ return ref.toJson(); }, subject));

    if (action)
        json.insert("action", std::visit([](auto&& ref){ return ref.toJson(); }, *action));

    XJsonObject::insertOptionalJsonValue(json, "reason", reason);
    insertOptionalModTool(json, modToolName);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->post("tools.ozone.inbox.appealActionedSubject", QJsonDocument{json}, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "Appeal actioned subject ok:" << reply;

            try {
                auto subjectView = ToolsOzoneInbox::SubjectView::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(subjectView));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxGetAccountStatus(const OzoneInboxAccountStatusCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.getAccountStatus", {}, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneInboxGetAccountStatus ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::GetAccountStatusOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxGetUnreadCounts(const OzoneInboxUnreadCountCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.getUnreadCount", {}, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "ozoneInboxGetUnreadCounts ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::UnreadCountOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output->mUnreadCounts));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxGetNotificationPreferences(const OzoneInboxNotificationPreferencesCb& successCb, const ErrorCb& errorCb)
{
    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->get("tools.ozone.inbox.getNotificationPreferences", {}, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "getNotificationPreferences ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::NotificationPreferencesOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output->mPreferences));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::ozoneInboxPutNotificationPreferences(
    std::optional<bool> reports, std::optional<bool> account, std::optional<bool> labels,
    const OzoneInboxNotificationPreferencesCb& successCb, const ErrorCb& errorCb)
{
    QJsonObject json;
    XJsonObject::insertOptionalJsonValue(json, "reports", reports);
    XJsonObject::insertOptionalJsonValue(json, "account", account);
    XJsonObject::insertOptionalJsonValue(json, "labels", labels);

    Xrpc::NetworkThread::Params httpHeaders;
    addAtprotoProxyHeader(httpHeaders, mServiceModeration);

    mXrpc->post("tools.ozone.inbox.putNotificationPreferences", QJsonDocument{json}, httpHeaders,
        [this, successCb, errorCb](const QJsonDocument& reply){
            qDebug() << "putNotificationPreferences ok:" << reply;

            try {
                auto output = ToolsOzoneInbox::NotificationPreferencesOutput::fromJson(reply.object());

                if (successCb)
                    successCb(std::move(output->mPreferences));
            }
            catch (InvalidJsonException& e) {
                invalidJsonError(e, errorCb);
            }
        },
        failure(errorCb),
        authToken());
}

void Client::oauthLogin(const QString& handle, const QString& did, const QString& clientId, const QString& redirectUrl, const QStringList& scope,
                        const OAuthLoginSuccessCb& successCb, const OAuthErrorCb& errorCb)
{
    // If we have a DID then use it for PDS resolution as we do not need to resolve
    // the handle anymore. For OAuth log we prefer to use a handle as that is shown
    // as the login hint to the user by the login website.
    const QString& userPdsResolution = did.isEmpty() ? handle : did;
    const QString& userLogin = handle.isEmpty() ? did : handle;

    setPdsFromUser(userPdsResolution,
        [this, presence=getPresence(), userLogin, clientId, redirectUrl, scope, successCb, errorCb]{
            if (!presence)
                return;

            mXrpc->enableOAuth(true);
            mXrpc->oauthLogin(userLogin, clientId, redirectUrl, scope, successCb, errorCb);
        },
        errorCb);
}

void Client::oauthLoginContinue(const QUrl& url,
                        const OAuthInitalTokenSuccessCb& successCb, const OAuthErrorCb& errorCb)
{
    mXrpc->oauthRequestInitialToken(url,
        [this, presence=getPresence(), successCb, errorCb](QString did, QString scope, QString accessToken, QString refreshToken){
            if (!presence)
                return;

            const QString& expectedDid = mXrpc->getDid();

            if (!expectedDid.isEmpty() && expectedDid != did)
            {
                qWarning() << "DID mismatch, expected:" << expectedDid << "got:" << did;

                if (errorCb)
                    errorCb(ATProtoErrorMsg::INVALID_TOKEN, "DID mismatch");

                return;
            }

            oauthCreateSessionContinue(did, scope, accessToken, refreshToken, successCb, errorCb);
        },
        errorCb);
}

void Client::oauthCreateSessionContinue(
    const QString& did, const QString& scope, const QString& accessToken, const QString& refreshToken,
    const OAuthInitalTokenSuccessCb& successCb, const OAuthErrorCb& errorCb)
{
    qDebug() << "Got tokens, get session";
    ComATProtoServer::Session session;
    session.mDid = did;
    session.mAccessJwt = accessToken;
    session.mRefreshJwt = refreshToken;

    resumeSession(session,
        [did, scope, accessToken, refreshToken, successCb]{
            successCb(did, scope, accessToken, refreshToken);
        },
        errorCb);
}

void Client::oauthRefreshToken(const QString& refreshToken,
                       const OAuthRefreshTokenSuccessCb& successCb, const OAuthErrorCb& errorCb)
{
    mXrpc->oauthRefreshToken(refreshToken, {}, successCb, errorCb);
}

void Client::oauthResumeSession(const QString& clientId,
                                const ComATProtoServer::Session& session,
                                const std::optional<OAuth::ScopeCheck>& scopeCheck,
                                const SuccessCb& successCb, const OAuthResumeSessionErrorCb& errorCb,
                                const QString& authDpopNonce)
{
    qDebug() << "Resume:" << session.mDid;

    mXrpc->setPDSFromDid(session.mDid,
        [this, presence=getPresence(), clientId, session, scopeCheck, successCb, errorCb, authDpopNonce]{
            if (!presence)
                return;

            mXrpc->enableOAuth(true);
            oautResumeSessionContinue(clientId, session, scopeCheck, successCb, errorCb, authDpopNonce);
        },
        [session, errorCb](const QString& error){
            if (errorCb)
                errorCb(ATProtoErrorMsg::PDS_NOT_FOUND, error, session.mAccessJwt, session.mRefreshJwt);
        });
}

void Client::oautResumeSessionContinue(
    const QString& clientId, const ComATProtoServer::Session& session,
    const std::optional<OAuth::ScopeCheck>& scopeCheck,
    const SuccessCb& successCb, const OAuthResumeSessionErrorCb& errorCb,
    const QString& authDpopNonce)
{
    mXrpc->oauthResumeSession(clientId, session.mRefreshJwt, scopeCheck,
        [this, presence=getPresence(), session, successCb, errorCb](QString newAccessToken, QString newRefreshToken){
            if (!presence)
                return;

            qDebug() << "Got tokens, resume session";
            ComATProtoServer::Session newSession(session);
            newSession.mAccessJwt = newAccessToken;
            newSession.mRefreshJwt = newRefreshToken;
            resumeSession(newSession,
                successCb,
                [newSession, errorCb](const QString& errorCode, const QString& errorMessage){
                    qWarning() <<  "Failed to resume:" << errorCode << "-" << errorMessage;
                    errorCb(errorCode, errorMessage, newSession.mAccessJwt, newSession.mRefreshJwt);
                });
        },
        [session, errorCb](const QString& errorCode, const QString& errorMessage){
            qWarning() << "Failed to resume:" << errorCode << "-" << errorMessage;

                // Map OAuth error for an invalid/expired token to the ATProto error INVALID_TOKEN,
                // so expired/revoked tokens will be handled correctly byt the caller.
                if (errorCode == OAuth::ERROR_INVALID_GRANT)
                    errorCb(ATProtoErrorMsg::INVALID_TOKEN, errorMessage, "", "");
                else
                    errorCb(errorCode, errorMessage, session.mAccessJwt, session.mRefreshJwt);
        },
        authDpopNonce);
}

void Client::oauthLogout(const QString& accessToken, const QString& refreshToken,
                 const OAuthLogoutSuccessCb& successCb)
{
    mXrpc->oauthLogout(accessToken, refreshToken, successCb);
}

#if defined(Q_OS_ANDROID) && defined(USE_ANDROID_KEYSTORE)
void Client::oauthSetDpopKeyAlias(const QString& alias)
{
    mXrpc->oauthSetDpopKeyAlias(alias);
}
#else
void Client::oauthSaveDpopKey(const QString& path, const QString& passPhrase)
{
    mXrpc->oauthSaveDpopKey(path, passPhrase);
}

void Client::oauthLoadDpopKey(const QString& path, const QString& passPhrase)
{
    mXrpc->oauthLoadDpopKey(path, passPhrase);
}
#endif

const QString& Client::authToken() const
{
    static const QString NO_TOKEN;
    return mSession ? mSession->mAccessJwt : NO_TOKEN;
}

const QString& Client::refreshToken() const
{
    static const QString NO_TOKEN;
    return mSession ? mSession->mRefreshJwt : NO_TOKEN;
}

Xrpc::NetworkThread::ErrorCb Client::failure(const ErrorCb& cb)
{
    return [this, presence=getPresence(), cb](const QString& err, const QJsonDocument& reply){
            if (presence)
                requestFailed(err, reply, cb);
        };
}

Xrpc::NetworkThread::ErrorCb Client::failureInvalidatePds(const QString& repo, const ErrorCb& cb)
{
    return [this, presence=getPresence(), repo, cb](const QString& err, const QJsonDocument& reply){
            if (!presence)
                return;

            auto& plcDirectory = mXrpc->getPlcDirectoryClient();
            plcDirectory.invalidatePdsCache(repo);
            requestFailed(err, reply, cb);
        };
}

void Client::invalidJsonError(InvalidJsonException& e, const ErrorCb& cb)
{
    qWarning() << e.msg();
    if (cb)
        cb(ERROR_INVALID_JSON, e.msg());
}

void Client::requestFailed(const QString& err, const QJsonDocument& json, const ErrorCb& errorCb)
{
    qInfo() << "Request failed:" << err;
    qInfo() << json;

    if (json.isNull())
    {
        if (errorCb)
            errorCb(err, err);

        return;
    }

    if (json.isEmpty())
    {
        if (errorCb)
            errorCb(ERROR_INVALID_JSON, err);

        return;
    }

    try {
        auto error = ATProtoError::fromJson(json);
        if (errorCb)
            errorCb(error->mError, error->mMessage);
    } catch (InvalidJsonException& e) {
        qWarning() << e.msg();
        if (errorCb)
            errorCb(ERROR_INVALID_JSON, err);
    }
}

void Client::setAcceptLabelersHeaderValue()
{
    mAcceptLabelersHeaderValue.clear();

    for (const auto& did : mLabelerDids)
    {
        if (!mAcceptLabelersHeaderValue.isEmpty())
            mAcceptLabelersHeaderValue.push_back(',');

        mAcceptLabelersHeaderValue.push_back(did);
    }

    qDebug() << "Labelers:" << mAcceptLabelersHeaderValue;
}

void Client::addAcceptLabelersHeader(Xrpc::NetworkThread::Params& httpHeaders) const
{
    if (!mAcceptLabelersHeaderValue.isEmpty())
        httpHeaders.push_back({"atproto-accept-labelers", mAcceptLabelersHeaderValue});
}

void Client::addAcceptLanguageHeader(Xrpc::NetworkThread::Params& httpHeaders, const QStringList& languages) const
{
    if (!languages.empty())
        httpHeaders.push_back({"Accept-Language", languages.join(',')});
}

void Client::addAtprotoProxyHeader(Xrpc::NetworkThread::Params& httpHeaders, const QString& did, const QString& serviceKey) const
{
    if (did.isEmpty() || serviceKey.isEmpty())
        return;

    const QString value = QString("%1#%2").arg(did, serviceKey);
    addAtprotoProxyHeader(httpHeaders, value);
}

void Client::addAtprotoProxyHeader(Xrpc::NetworkThread::Params& httpHeaders, const QString& value) const
{
    if (!value.isEmpty())
        httpHeaders.push_back({"atproto-proxy", value});
}

void Client::startAutoRefresh(std::chrono::milliseconds initialDelay, const AutoRefreshDoneCb& doneCb, const AutoRefreshSessionExpiredCb& sessionExpiredCb)
{
    qDebug() << "Start auto refresh, initial delay:" << initialDelay / 1ms << "ms";

    if (mSession)
        qDebug() << "Session:" << mSession->mHandle << "did:" << mSession->mDid;

    mAutoRefreshDoneCb = doneCb;
    mAutoRefreshSessionExpiredCb = sessionExpiredCb;

    if (initialDelay == 0ms)
        mAutoRefreshTimer.start(AUTO_REFRESH_INTERVAL);
    else
        mAutoRefreshIntialDelayTimer.start(initialDelay);
}

void Client::stopAutoRefresh()
{
    qDebug() << "Stop auto refresh";

    if (mSession)
        qDebug() << "Session:" << mSession->mHandle << "did:" << mSession->mDid;

    mAutoRefreshIntialDelayTimer.stop();
    mAutoRefreshTimer.stop();
}

void Client::autoRefreshSession(const std::function<void()>& cbDone)
{
    Q_ASSERT(mSession);

    if (!mSession)
    {
        qWarning() << "No session to refresh";

        if (cbDone)
            cbDone();

        stopAutoRefresh();

        if (mAutoRefreshSessionExpiredCb)
            mAutoRefreshSessionExpiredCb("Session lost");

        return;
    }

    qDebug() << "Auto refresh session:" << mSession->mHandle << "did:" << mSession->mDid;

    refreshSession(
        [this, presence=getPresence(), cbDone]{
            if (!presence)
                return;

            qDebug() << "Session refreshed:" << mSession->mHandle << "did:" << mSession->mDid;

            if (mAutoRefreshDoneCb)
                mAutoRefreshDoneCb();

            if (cbDone)
                cbDone();
        },
        [this, presence=getPresence(), cbDone](const QString& error, const QString& msg){
            if (!presence)
                return;

            qDebug() << "Session refresh failed:" << error << " - " << msg << "handle:" << mSession->mHandle << "did:" << mSession->mDid;

            if (ATProtoErrorMsg::isTokenFailure(error))
            {
                qWarning() << "Token expired, need to login again:" << mSession->mHandle << "did:" << mSession->mDid;

                if (cbDone)
                    cbDone();

                stopAutoRefresh();

                if (mAutoRefreshSessionExpiredCb)
                    mAutoRefreshSessionExpiredCb(msg);
            }
            else
            {
                qDebug() << "Refresh failed, wait for the next interval to refresh:" << mSession->mHandle << "did:" << mSession->mDid;

                // There is nothing we can do now. Signal that we are done.
                // Session will expire later if token is not valid anymore.
                if (mAutoRefreshDoneCb)
                    mAutoRefreshDoneCb();

                if (cbDone)
                    cbDone();
            }
        });
}

void Client::resolvePds(const QString& repo, const ErrorCb& errorCb, std::function<void(const QString& repo, const ErrorCb&, const QString& pds)> continueFunc)
{
    if (repo == getSessionDid())
    {
        continueFunc(repo, errorCb, "");
        return;
    }

    qDebug() << "Get PDS for:" << repo;
    auto& plcDirectory = mXrpc->getPlcDirectoryClient();

    plcDirectory.getPds(repo,
        [presence=getPresence(), repo, errorCb, continueFunc](const QString& pds){
            if (!presence)
                return;

            continueFunc(repo, errorCb, pds);
        },
        [repo, presence=getPresence(), errorCb](int errorCode, const QString& error){
            if (!presence)
                return;

            qWarning() << "Failed to get PDS:" << repo << errorCode << error;

            if (errorCb)
                errorCb(ATProtoErrorMsg::PDS_NOT_FOUND, error);
        });
}

void Client::setPdsFromUser(const QString& user, const SuccessCb& successCb, const ErrorCb& errorCb)
{
    if (user.startsWith("did:"))
    {
        qDebug() << "User is did:" << user;

        mXrpc->setPDSFromDid(user,
            successCb,
            [errorCb](const QString& error){
                if (errorCb)
                    errorCb(ATProtoErrorMsg::PDS_NOT_FOUND, error);
            });
    }
    else
    {
        qDebug() << "User is handle:" << user;

        mXrpc->setPDSFromHandle(user,
            successCb,
            [errorCb](const QString& error){
                if (errorCb)
                    errorCb(ATProtoErrorMsg::PDS_NOT_FOUND, error);
            });
    }
}

}
