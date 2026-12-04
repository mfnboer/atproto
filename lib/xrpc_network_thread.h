// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#pragma once
#include "client_callbacks.h"
#include "oauth.h"
#include "lexicon/app_bsky_actor.h"
#include "lexicon/app_bsky_feed.h"
#include "lexicon/com_atproto_server.h"
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <any>

namespace Xrpc {

class NetworkThread : public QThread
{
    Q_OBJECT
public:
    using DataType = std::variant<QByteArray, std::shared_ptr<QIODevice>>;
    using Params = QList<QPair<QString, QString>>;
    using ErrorCb = std::function<void(const QString& err, const QJsonDocument& json)>;
    using SuccessJsonCb = std::function<void(const QJsonDocument& json)>;
    using SuccessBytesCb = std::function<void(const QByteArray& bytes, const QString& contentType)>;
    using NewTokensCb = std::function<void(const QString& accessToken, const QString& refreshToken)>;

    // com.atproto.server
    using SuccessSessionCb = std::function<void(ATProto::ComATProtoServer::Session::SharedPtr)>;
    using SuccessGetSessionOutputCb = std::function<void(ATProto::ComATProtoServer::GetSessionOutput::SharedPtr)>;

    // app.bsky.actor
    using SuccessGetPreferencesOutputCb = std::function<void(ATProto::AppBskyActor::GetPreferencesOutput::SharedPtr)>;

    // oauth
    using OAuthLoginSuccessCb = std::function<void(QUrl redirectUrl, QString dpopKeyAlias)>; // alias only set on Androids
    using OAuthInitalTokenSuccessCb = std::function<void(QString did, QString scope, QString accessToken, QString refreshToken)>;
    using OAuthRefreshTokenSuccessCb = std::function<void(QString accessToken, QString refreshToken)>;
    using OAuthLogoutSuccessCb = std::function<void()>;
    using OAuthErrorCb = std::function<void(QString errorCode, QString errorMsg)>;

    using CallbackType = std::variant<
        SuccessJsonCb,
        SuccessBytesCb,

        // com.atproto.server
        SuccessSessionCb,
        SuccessGetSessionOutputCb,
        ATProto::ClientCallbacks::GetServiceAuthSuccessCb,

        // com.atproto.identity
        ATProto::ClientCallbacks::ResolveHandleSuccessCb,

        // app.bsky.actor
        ATProto::ClientCallbacks::GetProfileSuccessCb,
        ATProto::ClientCallbacks::GetProfilesSuccessCb,
        SuccessGetPreferencesOutputCb,
        ATProto::ClientCallbacks::SearchActorsSuccessCb,
        ATProto::ClientCallbacks::SearchActorsTypeaheadSuccessCb,
        ATProto::ClientCallbacks::GetSuggestionsSuccessCb,
        ATProto::ClientCallbacks::GetSuggestedFollowsSuccessCb,

        // app.bsky.bookmark
        ATProto::ClientCallbacks::GetBookmarksSuccessCb,

        // app.bsky.labeler
        ATProto::ClientCallbacks::GetServicesSuccessCb,

        // app.bsky.embed
        ATProto::ClientCallbacks::GetEmbedExternalViewCb,

        // app.bsky.feed
        ATProto::ClientCallbacks::GetFeedSuccessCb,
        ATProto::ClientCallbacks::GetFeedGeneratorSuccessCb,
        ATProto::ClientCallbacks::GetFeedGeneratorsSuccessCb,
        ATProto::ClientCallbacks::GetActorFeedsSuccessCb,
        ATProto::ClientCallbacks::GetPostThreadSuccessCb,
        ATProto::ClientCallbacks::GetPostVersionsSuccessCb,
        ATProto::ClientCallbacks::GetPostsSuccessCb,
        ATProto::ClientCallbacks::GetQuotesSuccessCb,
        ATProto::ClientCallbacks::SearchPostsSuccessCb,
        ATProto::ClientCallbacks::SearchPostsV2SuccessCb,
        ATProto::ClientCallbacks::GetLikesSuccessCb,
        ATProto::ClientCallbacks::GetRepostedBySuccessCb,

        // app.bsky.draft
        ATProto::ClientCallbacks::GetDraftsSuccessCb,

        // app.bsky.graph
        ATProto::ClientCallbacks::GetFollowsSuccessCb,
        ATProto::ClientCallbacks::GetFollowersSuccessCb,
        ATProto::ClientCallbacks::GetBlocksSuccessCb,
        ATProto::ClientCallbacks::GetMutesSuccessCb,
        ATProto::ClientCallbacks::GetListSuccessCb,
        ATProto::ClientCallbacks::GetListsSuccessCb,
        ATProto::ClientCallbacks::GetListsWithMembershipSuccessCb,
        ATProto::ClientCallbacks::GetStarterPackSuccessCb,
        ATProto::ClientCallbacks::GetStarterPacksSuccessCb,
        ATProto::ClientCallbacks::GetStarterPacksWithMembershipSuccessCb,
        ATProto::ClientCallbacks::SearchStaterPacksV2SuccessCb,

        // app.bsky.notification
        ATProto::ClientCallbacks::NotificationsSuccessCb,
        ATProto::ClientCallbacks::NotificationPreferencesSuccessCb,
        ATProto::ClientCallbacks::ListActivitySubscriptionsSuccessCb,

        // app.bsky.unspecced
        ATProto::ClientCallbacks::GetSuggestedStarterPacksCb,
        ATProto::ClientCallbacks::GetTrendsSuccessCb,

        // app.bsky.video
        ATProto::ClientCallbacks::VideoJobStatusOutputCb,
        ATProto::ClientCallbacks::GetVideoUploadLimitsCb,

        // chat.bsky.convo
        ATProto::ClientCallbacks::GetConvoMembersSuccessCb,
        ATProto::ClientCallbacks::GetMessagesSuccessCb,
        ATProto::ClientCallbacks::ConvoUnreadCountsSuccessCb,
        ATProto::ClientCallbacks::ConvoListSuccessCb,
        ATProto::ClientCallbacks::ConvoRequestListSuccessCb,
        ATProto::ClientCallbacks::ConvoSuccessCb,

        // chat.bsky.group
        ATProto::ClientCallbacks::JoinLinkPreviewsSuccessCb,
        ATProto::ClientCallbacks::JoinRequestsSuccessCb,

        // chat.bsky.notification
        ATProto::ClientCallbacks::ChatNotificationPreferencesSuccessCb
    >;

    struct Request
    {
        bool mIsPost = false;
        QNetworkRequest mXrpcRequest;
        DataType mData;
        QString mAccessJwt;
        int mResendCount = 0;
        int mDpopResendCount = 0;
        QDateTime mSendTime;
    };

    NetworkThread(int networkTransferTimeoutMs, const QString& pdsDpopNonce = {}, QObject* parent = nullptr);

    void setPDS(const QString& pds);
    void setUserAgent(const QString& userAgent);
    void setVideoHost(const QString& host);

    void postData(const QString& service, const NetworkThread::Params& params,
                  const DataType& data, const QString& mimeType, const Params& rawHeaders,
                  const CallbackType& successCb, const ErrorCb& errorCb, const QString& accessJwt,
                  bool isServiceAuthToken);
    void postJson(const QString& service, const QJsonDocument& json, const Params& rawHeaders,
                  const CallbackType& successCb, const ErrorCb& errorCb, const QString& accessJwt,
                  bool isServiceAuthToken);
    void get(const QString& service, const Params& params, const Params& rawHeaders,
             const CallbackType& successCb, const ErrorCb& errorCb, const QString& accessJwt,
             bool isServiceAuthToken, const QString& pds);

    // OAuth
    // OAuth is done from the network thread. Creating DPoP proofs is expensive (15ms on Android).
    // openssl on Android can do it in 2ms, but the Android Keystore offers better security and
    // key storage.
    void enableOAuth(const QString& clientId);
    void disableOAuth();
    void setDpopNonces(const QString& pdsDpopNonce, const QString& authDpopNonce);
    void setOAuthNewTokensCb(const NewTokensCb& cb);

    void oauthLogin(const QString& user, const QString& clientId,
                    const QString& redirectUrl, const QStringList& scope,
                    const OAuthLoginSuccessCb& successCb, const OAuthErrorCb& errorCb);
    void oauthRequestInitialToken(const QUrl& url,
                                  const OAuthInitalTokenSuccessCb& successCb, const OAuthErrorCb& errorCb);

    // invalid_grant error will be mapped to InvalidToken error to make it the same as atproto.
    void oauthRefreshToken(const QString& refreshToken,
                           const std::optional<ATProto::OAuth::ScopeCheck>& scopeCheck,
                           const OAuthRefreshTokenSuccessCb& successCb, const OAuthErrorCb& errorCb);

    void oauthResumeSession(const QString& clientId, const QString& refreshToken,
                            const std::optional<ATProto::OAuth::ScopeCheck>& scopeCheck,
                            const OAuthRefreshTokenSuccessCb& successCb, const OAuthErrorCb& errorCb,
                            const QString& authDpopNonce = {});
    void oauthLogout(const QString& accessToken, const QString& refreshToken,
                     const OAuthLogoutSuccessCb& successCb);

#if defined(Q_OS_ANDROID) && defined(USE_ANDROID_KEYSTORE)
    const QString& oauthDpopKeyGetAlias() const;
    void oauthSetDpopKeyAlias(const QString& alias);
#else
    void oauthSaveDpopKey(const QString& path, const QString& passPhrase);
    void oauthLoadDpopKey(const QString& path, const QString& passPhrase);
#endif

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void requestSuccessJson(QJsonDocument json, SuccessJsonCb cb);
    void requestSuccessBytes(QByteArray bytes, SuccessBytesCb cb, QString contentType);
    void requestSuccessDecoded(std::any decoded, CallbackType cb);

    // com.atproto.server
    void requestSuccessSession(ATProto::ComATProtoServer::Session::SharedPtr, SuccessSessionCb);

    void requestError(QString error, QJsonDocument json, ErrorCb cb);
    void requestInvalidJsonError(QString exceptionMsg, ErrorCb cb);

    // OAuth
    void oauthLoginRedirect(QUrl url, QString alias, OAuthLoginSuccessCb cb);
    void oauthLoginFailed(QString errorCode, QString errorMsg, OAuthErrorCb cb);
    void oauthRequestInitialTokenSuccess(QString did, QString scope, QString accessToken, QString refreshToken, OAuthInitalTokenSuccessCb cb);
    void oauthRequestInitialTokenFailed(QString errorCode, QString errorMsg, OAuthErrorCb cb);
    void oauthRefreshTokenSucces(QString accessToken, QString refreshToken, OAuthRefreshTokenSuccessCb cb);
    void oauthRefreshTokenFailed(QString errorCode, QString errorMsg, OAuthErrorCb cb);
    void oauthLoggedOut(OAuthLogoutSuccessCb cb);
    void pdsDpopNonceChanged(QString nonce);
    void authDpopNonceChanged(QString nonce);

protected:
    virtual void run() override;

private:
    QUrl buildUrl(const QString& service, const QString& pds = {}) const;
    QUrl buildUrl(const QString& service, const Params& params, const QString& pds = {}) const;
    void setUserAgentHeader(QNetworkRequest& request) const;
    void setAuthorization(Request& request, const QString& accessJwt, bool isServiceAuthToken) const;
    void setAuthorizationDpop(Request& request, const QString& accessJwt) const;
    void setAuthorizationBearer(Request& request, const QString& accessJwt) const;
    void setRawHeaders(QNetworkRequest& request, const Params& params) const;

    void setAccessJwt(const QString &jwt);
    void updateSessionTokens(ATProto::ComATProtoServer::Session::SharedPtr session);
    void sendRequest(Request& request, const CallbackType& successCb, const ErrorCb& errorCb);
    bool resendRequest(Request request, const CallbackType& successCb, const ErrorCb& errorCb);
    bool resendRequestWithNewToken(Request request, const CallbackType& successCb, const ErrorCb& errorCb);
    bool resendWithNewDpopNonce(Request request, const CallbackType& successCb, const ErrorCb& errorCb);
    bool mustResend(QNetworkReply::NetworkError error) const;
    void invokeCallback(CallbackType successCb, const ErrorCb& errorCb, QByteArray data, const QString& contentType);
    void replyFinished(const Request& request, QNetworkReply* reply,
                       CallbackType successCb, const ErrorCb& errorCb,
                       std::shared_ptr<bool> errorHandled);
    void networkError(const Request& request, QNetworkReply* reply, QNetworkReply::NetworkError errorCode,
                      const CallbackType& successCb, const ErrorCb& errorCb,
                      std::shared_ptr<bool> errorHandled);
    void sslErrors(QNetworkReply* reply, const QList<QSslError>& errors, const ErrorCb& errorCb, std::shared_ptr<bool> errorHandled);

    void oauthCleanup();
    void setPdsDpopNonce(const QString& nonce);

    struct Task
    {
        Request mRequest;
        CallbackType mCb;
    };

    QNetworkAccessManager* mNetwork;
    int mNetworkTransferTimeoutMs;
    QString mPDS;
    QString mUserAgent;
    QString mVideoHost;

    ATProto::JsonWebKey mDpopKey;
    std::unique_ptr<ATProto::OAuth> mOAuth;
    QString mOAuthState;
    QString mOAuthIssuer;
    QString mPdsDpopNonce;
    QString mAccessJwt;
    NewTokensCb mOAuthNewTokensCb;
};

}
