// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "xrpc_client.h"
#include "function_utils.h"

namespace Xrpc {

using namespace std::chrono_literals;

static QNetworkAccessManager* makeNetwork(int networkTransferTimeoutMs, QObject* parent)
{
    auto* network = new QNetworkAccessManager(parent);
    network->setAutoDeleteReplies(true);
    network->setTransferTimeout(networkTransferTimeoutMs);
    return network;
}

Client::Client(const QString& host, int networkTransferTimeoutMs, const QString& pdsDpopNonce) :
    mNetwork(makeNetwork(networkTransferTimeoutMs, this)),
    mPlcDirectoryClient(mNetwork),
    mIdentityResolver(mNetwork),
    mNetworkThread(new NetworkThread(networkTransferTimeoutMs, pdsDpopNonce))
{
    init(host, networkTransferTimeoutMs);
}

Client::Client(QNetworkAccessManager* network, const QString& host, const QString& pdsDpopNonce) :
    mNetwork(network),
    mPlcDirectoryClient(mNetwork),
    mIdentityResolver(mNetwork),
    mNetworkThread(new NetworkThread(network->transferTimeout(), pdsDpopNonce))
{
    init(host, network->transferTimeout());
}

void Client::init(const QString& host, int networkTransferTimeoutMs)
{
    qDebug() << "Host:" << host;
    qDebug() << "Network transfer timeout:" << networkTransferTimeoutMs;
    qDebug() << "Device supports OpenSSL:" << QSslSocket::supportsSsl();
    qDebug() << "OpenSSL lib:" << QSslSocket::sslLibraryVersionString();
    qDebug() << "OpenSSL lib build:" << QSslSocket::sslLibraryBuildVersionString();

    if (!host.isEmpty())
    {
        setPDS(host, "");
        mNetworkThread->setPDS(mPDS);
    }

    if (mNetworkThread->moveToThread(mNetworkThread.get()))
        qDebug() << "Moved network thread";
    else
        qWarning() << "Failed to move network thread";

    qDebug() << "Thread:" << QThread::currentThreadId();

    connect(mNetworkThread.get(), &NetworkThread::requestSuccessDecoded, this, &Client::doDecodedCallback);

    connect(mNetworkThread.get(), &NetworkThread::requestSuccessJson, this, &Client::doCallback<NetworkThread::SuccessJsonCb, QJsonDocument>);

    connect(mNetworkThread.get(), &NetworkThread::requestSuccessBytes, this,
        [](QByteArray bytes, NetworkThread::SuccessBytesCb cb, QString contentType) {
            cb(std::move(bytes), std::move(contentType));
        });

    // com.atproto.server
    connect(mNetworkThread.get(), &NetworkThread::requestSuccessSession, this, &Client::doCallback<NetworkThread::SuccessSessionCb, ATProto::ComATProtoServer::Session::SharedPtr>);

    // oauth
    connect(mNetworkThread.get(), &NetworkThread::oauthLoginRedirect, this,
        [](QUrl url, QString alias, NetworkThread::OAuthLoginSuccessCb cb){ cb(std::move(url), std::move(alias)); });

    connect(mNetworkThread.get(), &NetworkThread::oauthLoginFailed, this,
        [](QString error, QString msg, NetworkThread::OAuthErrorCb cb){ cb(std::move(error), std::move(msg)); });

    connect(mNetworkThread.get(), &NetworkThread::oauthRequestInitialTokenSuccess, this,
        [](QString did, QString scope, QString accessToken, QString refreshToken, NetworkThread::OAuthInitalTokenSuccessCb cb){
            cb(std::move(did), std::move(scope), std::move(accessToken), std::move(refreshToken));
        });

    connect(mNetworkThread.get(), &NetworkThread::oauthRequestInitialTokenFailed, this,
        [](QString error, QString msg, NetworkThread::OAuthErrorCb cb){ cb(std::move(error), std::move(msg)); });

    connect(mNetworkThread.get(), &NetworkThread::oauthRefreshTokenSucces, this,
        [](QString accessToken, QString refreshToken, NetworkThread::OAuthRefreshTokenSuccessCb cb){
            cb(std::move(accessToken), std::move(refreshToken));
        });

    connect(mNetworkThread.get(), &NetworkThread::oauthRefreshTokenFailed, this,
        [](QString error, QString msg, NetworkThread::OAuthErrorCb cb){ cb(std::move(error), std::move(msg)); });

    connect(mNetworkThread.get(), &NetworkThread::oauthLoggedOut, this,
        [](NetworkThread::OAuthLogoutSuccessCb cb){ cb(); });

    connect(mNetworkThread.get(), &NetworkThread::pdsDpopNonceChanged, this, &Client::pdsDpopNonceChanged);
    connect(mNetworkThread.get(), &NetworkThread::authDpopNonceChanged, this, &Client::authDpopNonceChanged);

    // errors
    connect(mNetworkThread.get(), &NetworkThread::requestError, this,
        [](QString error, QJsonDocument json, NetworkThread::ErrorCb cb) {
            cb(std::move(error), std::move(json));
        });

    connect(mNetworkThread.get(), &NetworkThread::requestInvalidJsonError, this,
        [](QString error, NetworkThread::ErrorCb cb) {
            auto json = QJsonDocument::fromJson("{}");
            cb(std::move(error), std::move(json));
        });

    connect(this, &Client::postDataToNetwork, mNetworkThread.get(), &NetworkThread::postData, Qt::QueuedConnection);
    connect(this, &Client::postJsonToNetwork, mNetworkThread.get(), &NetworkThread::postJson, Qt::QueuedConnection);
    connect(this, &Client::getToNetwork, mNetworkThread.get(), &NetworkThread::get, Qt::QueuedConnection);
    connect(this, &Client::pdsChanged, mNetworkThread.get(), &NetworkThread::setPDS, Qt::QueuedConnection);
    connect(this, &Client::oauthDisabled, mNetworkThread.get(), &NetworkThread::disableOAuth, Qt::QueuedConnection);
    connect(this, &Client::dpopNoncesChanged, mNetworkThread.get(), &NetworkThread::setDpopNonces, Qt::QueuedConnection);
    connect(this, &Client::userAgentChanged, mNetworkThread.get(), &NetworkThread::setUserAgent, Qt::QueuedConnection);
    connect(this, &Client::videoHostChanged, mNetworkThread.get(), &NetworkThread::setVideoHost, Qt::QueuedConnection);
    connect(this, &Client::oauthNewTokensCbChanged, mNetworkThread.get(), &NetworkThread::setOAuthNewTokensCb, Qt::QueuedConnection);

    connect(this, &Client::oauthLogin, mNetworkThread.get(), &NetworkThread::oauthLogin, Qt::QueuedConnection);
    connect(this, &Client::oauthRequestInitialToken, mNetworkThread.get(), &NetworkThread::oauthRequestInitialToken, Qt::QueuedConnection);
    connect(this, &Client::oauthRefreshToken, mNetworkThread.get(), &NetworkThread::oauthRefreshToken, Qt::QueuedConnection);
    connect(this, &Client::oauthResumeSession, mNetworkThread.get(), &NetworkThread::oauthResumeSession, Qt::QueuedConnection);
    connect(this, &Client::oauthLogout, mNetworkThread.get(), &NetworkThread::oauthLogout, Qt::QueuedConnection);

#if defined(Q_OS_ANDROID) && defined(USE_ANDROID_KEYSTORE)
    connect(this, &Client::oauthSetDpopKeyAlias, mNetworkThread.get(), &NetworkThread::oauthSetDpopKeyAlias, Qt::QueuedConnection);
#else
    connect(this, &Client::oauthSaveDpopKey, mNetworkThread.get(), &NetworkThread::oauthSaveDpopKey, Qt::QueuedConnection);
    connect(this, &Client::oauthLoadDpopKey, mNetworkThread.get(), &NetworkThread::oauthLoadDpopKey, Qt::QueuedConnection);
#endif

    qDebug() << "Start network thread";
    mNetworkThread->start();
}

Client::~Client()
{
    qDebug() << "Destroy client";
    mNetworkThread->exit();
    mNetworkThread->wait(1000);
    qDebug() << "XRPC network thread stopped";
}

template<typename CallbackType, typename ArgType>
void Client::doCallback(ArgType arg, CallbackType cb)
{
    if constexpr (std::is_same_v<std::decay_t<CallbackType>, NetworkThread::SuccessJsonCb>)
        cb(std::move(arg));
}

void Client::doDecodedCallback(std::any arg, NetworkThread::CallbackType cb)
{
    std::visit([arg](auto&& cbFun){
        using T = std::decay_t<decltype(cbFun)>;

        if constexpr (!std::is_same_v<T, NetworkThread::SuccessJsonCb> &&
                      !std::is_same_v<T, NetworkThread::SuccessBytesCb>)

        {
            using callBackArgType = ATProto::func_arg_t<T, 0>;

            try {
                auto argument = std::any_cast<callBackArgType>(arg);
                cbFun(argument);
            } catch (std::bad_any_cast& e) {
                qWarning() << "CALLBACK FAILURE:" << e.what();
            }
        }
    }, cb);
}

void Client::setUserAgent(const QString& userAgent)
{
    mPlcDirectoryClient.setUserAgent(userAgent);
    mIdentityResolver.setUserAgent(userAgent);
    emit userAgentChanged(userAgent);
}

void Client::setVideoHost(const QString& host)
{
    emit videoHostChanged(host);
}

void Client::setOAuthNewTokensCb(const NetworkThread::NewTokensCb& cb)
{
    emit oauthNewTokensCbChanged(cb);
}

void Client::enableOAuth(bool enable)
{
    mOAuthEnabled = enable;

    if (!enable)
        emit oauthDisabled();
}

void Client::setDpopNonces(const QString& pdsDpopNonce, const QString& authDpopNonce)
{
    emit dpopNoncesChanged(pdsDpopNonce, authDpopNonce);
}

void Client::setPDS(const QString& pds, const QString& did)
{
    if (pds.startsWith("http"))
        mPDS = pds;
    else
        mPDS = "https://" + pds;

    mDid = did;
    qDebug() << "PDS:" << mPDS << "DID:" << did;
    emit pdsChanged(mPDS);
}

void Client::setPDSFromSession(const ATProto::ComATProtoServer::Session& session)
{
    const auto pds = session.getPDS();

    if (pds)
        setPDS(*pds, session.mDid);
    else
        qDebug() << "No PDS in session, handle:" << session.mHandle << "did:" << session.mDid;
}

void Client::setPDSFromDid(const QString& did, const SetPdsSuccessCb& successCb, const SetPdsErrorCb& errorCb)
{
    qDebug() << "Set PDS from DID:" << did;

    if (!mPDS.isEmpty() && mDid == did)
    {
        qDebug() << "PDS already set:" << mPDS << "DID:" << did;
        QTimer::singleShot(0, this, [successCb]{
            if (successCb)
                successCb();
        });

        return;
    }

    mPlcDirectoryClient.getPds(did,
        [this, presence=getPresence(), did, successCb](const QString& pds){
            if (!presence)
                return;

            setPDS(pds, did);

            if (successCb)
                successCb();
        },
        [this, did, presence=getPresence(), successCb, errorCb](int errorCode, const QString& error){
            if (!presence)
                return;

            qWarning() << "Failed to set PDS:" << did << errorCode << error;

            if (!mPDS.isEmpty())
            {
                qDebug() << "Initial point of contact:" << mPDS;

                if (successCb)
                    successCb();
            }
            else
            {
                if (errorCb)
                    errorCb(QString("Could not get PDS: %1 %2, DID: %3").arg(errorCode).arg(error, did));
            }
        });
}

void Client::setPDSFromHandle(const QString& handle, const SetPdsSuccessCb& successCb, const SetPdsErrorCb& errorCb)
{
    qDebug() << "Set PDS from handle:" << handle;

    mIdentityResolver.resolveHandle(handle,
        [this, presence=getPresence(), successCb, errorCb](const QString& did){
            if (!presence)
                return;

            setPDSFromDid(did, successCb, errorCb);
        },
        [this, presence=getPresence(), handle, successCb, errorCb](const QString& error){
            if (!presence)
                return;

            qWarning() << "Failed resolve handle:" << handle << "error:" << error;

            if (!mPDS.isEmpty())
            {
                qDebug() << "Initial point of contact:" << mPDS;

                if (successCb)
                    successCb();
            }
            else
            {
                if (errorCb)
                    errorCb(error);
            }
        });
}

void Client::post(const QString& service, const QJsonDocument& json, const NetworkThread::Params& rawHeaders,
                  const NetworkThread::CallbackType& successCb, const NetworkThread::ErrorCb& errorCb,
                  const QString& accessJwt, bool isServiceAuthToken)
{
    Q_ASSERT(!service.isEmpty());
    Q_ASSERT(errorCb);
    emit postJsonToNetwork(service, json, rawHeaders, successCb, errorCb, accessJwt, isServiceAuthToken);
}

void Client::post(const QString& service, const NetworkThread::Params& params, const NetworkThread::DataType& data,
                  const QString& mimeType, const NetworkThread::Params& rawHeaders,
                  const NetworkThread::SuccessJsonCb& successCb, const NetworkThread::ErrorCb& errorCb,
                  const QString& accessJwt, bool isServiceAuthToken)
{
    Q_ASSERT(!service.isEmpty());
    Q_ASSERT(successCb);
    Q_ASSERT(errorCb);
    emit postDataToNetwork(service, params, data, mimeType, rawHeaders, successCb, errorCb, accessJwt, isServiceAuthToken);
}

void Client::get(const QString& service, const NetworkThread::Params& params, const NetworkThread::Params& rawHeaders,
                 const NetworkThread::CallbackType& successCb, const NetworkThread::ErrorCb& errorCb,
                 const QString& accessJwt, bool isServiceAuthToken, const QString& pds)
{
    Q_ASSERT(!service.isEmpty());
    Q_ASSERT(errorCb);
    emit getToNetwork(service, params, rawHeaders, successCb, errorCb, accessJwt, isServiceAuthToken, pds);
}

}
