// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "app_bsky_feed_include.h"
#include "app_bsky_graph_include.h"
#include "app_bsky_notification_include.h"
#include "com_atproto_label.h"
#include "com_atproto_repo.h"
#include "lexicon.h"
#include "string_enum.h"
#include <QJsonDocument>
#include <unordered_set>

namespace ATProto {

namespace AppBskyEmbed {
struct External;
struct ExternalView;
}

namespace AppBskyActor {

struct ProfileViewBasic;

// app.bsky.actor.contentVisibilityDeclaration
struct ContentVisibilityDeclaration
{
    bool mHideFromAlgorithmicRecommendations = false;
    QJsonObject mJson;

    using SharedPtr = std::shared_ptr<ContentVisibilityDeclaration>;

    QJsonObject toJson() const;

    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.contentVisibilityDeclaration";
};

// app.bsky.actor.defs#verificationView
struct VerificationView
{
    QString mIssuer; // DID
    std::optional<QString> mIssuerDisplayName; // issuer
    std::optional<QString> mIssuerHandle; // issuer
    QString mUri; // at-uri of the verification record
    bool mIsValid = false;
    QDateTime mCreatedAt;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<VerificationView>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

enum class VerifiedStatusEnum
{
    VALID,
    INVALID,
    NONE,
    UNKNOWN
};
using VerifiedStatus = StringEnum<VerifiedStatusEnum, VerifiedStatusEnum::UNKNOWN>;

// app.bsky.actor.defs#verificationState
struct VerificationState
{
    VerificationView::List mVerifications;
    VerifiedStatus mVerifiedStatus = VerifiedStatusEnum::UNKNOWN;
    VerifiedStatus mTrustedVerifierStatus = VerifiedStatusEnum::UNKNOWN;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<VerificationState>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#knownFollowers
struct KnownFollowers
{
    static constexpr int MAX_COUNT = 5;

    int mCount = 0;
    std::vector<std::shared_ptr<ProfileViewBasic>> mFollowers;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<KnownFollowers>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#viewerState
struct ViewerState
{
    bool mMuted = false;
    bool mMutedOnlyReposts = false;
    bool mMutedOnlyQuotePosts = false;
    bool mBlockedBy = false;
    std::optional<QString> mBlocking;
    std::optional<QString> mFollowing;
    std::optional<QString> mFollowedBy;
    AppBskyGraph::ListViewBasic::SharedPtr mMutedByList;
    AppBskyGraph::ListViewBasic::SharedPtr mBlockingByList;
    KnownFollowers::SharedPtr mKnownFollowers;
    AppBskyNotification::ActivitySubscription::SharedPtr mActivitySubscription;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ViewerState>;
    static SharedPtr fromJson(const QJsonObject& json);
};

enum class ActorStatus
{
    LIVE,
    UNKNOWN
};
ActorStatus stringToActorStatus(const QString& str);
QString actorStatusToString(ActorStatus status, const QString& unknown);

// app.bsky.actor.status
struct Status
{
    using EmbedType = std::variant<std::shared_ptr<AppBskyEmbed::External>>;

    QString mRawStatus;
    ActorStatus mStatus = ActorStatus::UNKNOWN;
    std::optional<EmbedType> mEmbed;
    std::optional<int> mDurationMinutes; // minimum = 1
    QDateTime mCreatedAt;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<Status>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.status";
};

// app.bsky.actor.defs#statusView
struct StatusView
{
    using EmbedType = std::variant<std::shared_ptr<AppBskyEmbed::ExternalView>>;

    std::optional<QString> mUri;
    std::optional<QString> mCid;
    QString mRawStatus;
    ActorStatus mStatus = ActorStatus::UNKNOWN;
    QJsonObject mRecord;
    std::optional<EmbedType> mEmbed;
    ComATProtoLabel::Label::List mLabels;
    std::optional<QDateTime> mExpiresAt;
    std::optional<bool> mIsActive;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<StatusView>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// chat.bsky.actor.declaration enum
enum class AllowIncomingType
{
    ALL,
    NONE,
    FOLLOWING
};
AllowIncomingType stringToAllowIncomingType(const QString& str);
QString allowIncomingTypeToString(AllowIncomingType allowIncoming);

// app.bsky.actor.defs#profileAssociatedChat
struct ProfileAssociatedChat
{
    AppBskyActor::AllowIncomingType mAllowIncoming = AllowIncomingType::FOLLOWING;
    std::optional<AppBskyActor::AllowIncomingType> mAllowGroupInvites;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileAssociatedChat>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileAssociatedActivitySubscription
enum class AllowSubscriptionsType
{
    FOLLOWERS,
    MUTUALS,
    NONE
};

AllowSubscriptionsType stringToAllowSubscriptionsType(const QString& str);
QString allowSubscriptionsTypeToString(AllowSubscriptionsType allowSubscriptions);

struct ProfileAssociatedActivitySubscription
{
    AllowSubscriptionsType mAllowSubscriptions = AllowSubscriptionsType::FOLLOWERS;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileAssociatedActivitySubscription>;
    static SharedPtr fromJson(const QJsonObject& json);
};

enum class ShowButtonToEnum
{
    USERS_I_FOLLOW,
    EVERYONE,
    NONE,
    UNKNOWN
};
using ShowButtonTo = StringEnum<ShowButtonToEnum, ShowButtonToEnum::UNKNOWN>;

// app.bsky.actor.defs#profileAssociatedGerm
struct ProfileAssociatedGerm
{
    QString mMessageMeUrl;
    ShowButtonTo mShowButtonTo;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileAssociatedGerm>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileAssociated
struct ProfileAssociated
{
    int mLists = 0;
    int mFeeds = 0;
    int mStarterPacks = 0;
    bool mLabeler = false;
    ProfileAssociatedChat::SharedPtr mChat; // optional
    ProfileAssociatedActivitySubscription::SharedPtr mActivitySubscription; // optional
    ProfileAssociatedGerm::SharedPtr mGerm; // optional

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileAssociated>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileLinkView
struct ProfileLinkView
{
    QString mUri;
    QString mCid;
    QString mUrl;
    std::optional<QString> mTitle;
    std::optional<QString> mIcon;
    ComATProtoLabel::Label::List mLabels;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileLinkView>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileViewBasic
struct ProfileViewBasic
{
    QString mDid;
    QString mHandle;
    std::optional<QString> mDisplayName; // max 64 graphemes, 640 bytes
    std::optional<QString> mPronouns; // max 20 graphemes, 200 bytes
    std::optional<QString> mAvatar; // URL
    ProfileAssociated::SharedPtr mAssociated; // optional
    ViewerState::SharedPtr mViewer; // optional
    ComATProtoLabel::Label::List mLabels;
    std::optional<QDateTime> mCreatedAt;
    VerificationState::SharedPtr mVerification; // optional
    StatusView::SharedPtr mStatus; // optional

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ProfileViewBasic>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileView
struct ProfileView
{
    QString mDid;
    QString mHandle;
    std::optional<QString> mDisplayName; // max 64 graphemes, 640 bytes
    std::optional<QString> mPronouns; // max 20 graphemes, 200 bytes
    std::optional<QString> mAvatar; // URL
    ProfileAssociated::SharedPtr mAssociated; // optional
    std::optional<QString> mDescription; // max 256 graphemes, 2560 bytes
    std::optional<QDateTime> mIndexedAt;
    std::optional<QDateTime> mCreatedAt;
    ViewerState::SharedPtr mViewer; // optional
    ComATProtoLabel::Label::List mLabels;
    VerificationState::SharedPtr mVerification; // optional
    StatusView::SharedPtr mStatus; // optional

    QJsonObject toJson() const; // partial serialization

    using SharedPtr = std::shared_ptr<ProfileView>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#profileViewDetailed
struct ProfileViewDetailed
{
    QString mDid;
    QString mHandle;
    std::optional<QString> mDisplayName; // max 64 graphemes, 640 bytes
    std::optional<QString> mPronouns; // max 20 graphemes, 200 bytes
    std::optional<QString> mAvatar; // URL
    std::optional<QString> mBanner; // URL
    std::optional<QString> mDescription; // max 256 graphemes, 2560 bytes
    int mFollowersCount = 0;
    int mFollowsCount = 0;
    int mPostsCount = 0;
    ProfileAssociated::SharedPtr mAssociated; // optional
    std::optional<QDateTime> mIndexedAt;
    std::optional<QDateTime> mCreatedAt;
    ViewerState::SharedPtr mViewer; // optional
    ComATProtoLabel::Label::List mLabels;
    ComATProtoRepo::StrongRef::SharedPtr mPinnedPost; // optional
    ProfileLinkView::List mLinks; // optional
    VerificationState::SharedPtr mVerification; // optional
    StatusView::SharedPtr mStatus; // optional

    using SharedPtr = std::shared_ptr<ProfileViewDetailed>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.getProfiles#output
struct GetProfilesOutput
{
    ProfileViewDetailed::List mProfiles;

    using SharedPtr = std::shared_ptr<GetProfilesOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.link
struct Link
{
    QString mUrl;
    std::optional<QString> mTitle;
    static constexpr int MAX_GRAPHEMES_TITLE = 40;
    static constexpr int MAX_BYTES_TITLE = 320;
    Blob::SharedPtr mIcon; // optional
    static constexpr int MAX_BYTES_ICON = 100'000;
    QDateTime mCreatedAt;
    std::optional<ComATProtoLabel::SelfLabels::Variant> mLabels;

    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<Link>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.link";
};

// app.bsky.actor.profile
struct Profile
{
    std::optional<QString> mDisplayName;
    std::optional<QString> mDescription;
    std::optional<QString> mPronouns;
    Blob::SharedPtr mAvatar; // optional
    static constexpr int MAX_BYTES_AVATAR = 1'000'000;
    Blob::SharedPtr mBanner; // optional
    static constexpr int MAX_BYTES_BANNER = 1'000'000;
    std::optional<ComATProtoLabel::SelfLabels::Variant> mLabels;
    ComATProtoRepo::StrongRef::SharedPtr mJoinedViaStarterPack; // optional
    ComATProtoRepo::StrongRef::SharedPtr mPinndedPost; // optional
    ComATProtoRepo::StrongRef::List mLinks; // optional
    static constexpr int MAX_LINKS = 10;
    std::optional<QDateTime> mCreatedAt;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<Profile>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.profile";
};

// For the user preferences we store the received json object.
// When sending preferences we take this object and update the modified parts.
// This way we can send back any unknown parts (from future proto updates) unchanged.
// Unfortunately you cannot send partial prefereces. Anything not sent will be
// erased by Bluesky, i.e. if you do not send the birthdate, then the birthdate will
// be erased.

// app.bsky.actor.defs#adultContentPref
struct AdultContentPref
{
    bool mEnabled = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<AdultContentPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#adultContentPref";
};

// app.bsky.actor.defs#contentLabelPref
struct ContentLabelPref
{
    enum class Visibility
    {
        SHOW,
        WARN,
        HIDE,
        UNKNOWN
    };
    static Visibility stringToVisibility(const QString& str);
    static QString visibilityToString(Visibility visibility, const QString& unknown);

    std::optional<QString> mLabelerDid; // not set means global label
    QString mLabel;
    Visibility mVisibility = Visibility::UNKNOWN;
    QString mRawVisibility;
    QJsonObject mJson;

    bool isGlobal() const { return !mLabelerDid; }
    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ContentLabelPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#contentLabelPref";
};

// app.bsky.actor.defs#savedFeedsPref
struct SavedFeedsPref
{
    std::vector<QString> mPinned;
    std::vector<QString> mSaved;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<SavedFeedsPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#savedFeedsPref";
};

enum class SavedFeedType
{
    FEED,
    LIST,
    TIMELINE,
    UNKNOWN
};
SavedFeedType stringToSavedFeedType(const QString& str);
QString savedFeedTypeToString(SavedFeedType savedFeedType, const QString& unknown);

// app.bsky.actor.defs#savedFeed
struct SavedFeed
{
    QString mId;
    QString mRawType;
    SavedFeedType mType = SavedFeedType::UNKNOWN;
    QString mValue;
    bool mPinned = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<SavedFeed>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#savedFeedsPrefV2
struct SavedFeedsPrefV2
{
    SavedFeed::List mItems;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<SavedFeedsPrefV2>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#savedFeedsPrefV2";
};

// app.bsky.actor.defs#personalDetailsPref
struct PersonalDetailsPref
{
    std::optional<QDateTime> mBirthDate;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<PersonalDetailsPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#personalDetailsPref";
};

// app.bsky.actor.defs#feedViewPref
struct FeedViewPref
{
    QString mFeed;
    bool mHideReplies = false;
    bool mHideRepliesByUnfollowed = false;
    int mHideRepliesByLikeCount = 0;
    bool mHideReposts = false;
    bool mHideQuotePosts = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<FeedViewPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#feedViewPref";
};

// app.bsky.actor.defs#threadViewPref
struct ThreadViewPref
{
    std::optional<QString> mSort; // enum not implemented
    bool mPrioritizeFollowedUsers = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<ThreadViewPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#threadViewPref";
};

// app.bsky.actor.defs#mutedWordTarget
enum class MutedWordTarget
{
    CONTENT,
    TAG,
    UNKNOWN
};
MutedWordTarget stringToMutedWordTarget(const QString& str);
QString mutedWordTargetToString(MutedWordTarget target);

enum class ActorTarget
{
    ALL,
    EXCLUDE_FOLLOWING,
    UNKNOWN
};
ActorTarget stringToActorTarget(const QString& str);
QString actorTargetToString(ActorTarget target);

// app.bsky.actor.defs#mutedWord
struct MutedWord
{
    struct Target
    {
        MutedWordTarget mTarget = MutedWordTarget::UNKNOWN;
        QString mRawTarget;
    };

    QString mValue;
    std::vector<Target> mTargets;
    ActorTarget mActorTarget = ActorTarget::ALL;
    QString mRawActorTarget = QStringLiteral("all");
    std::optional<QDateTime> mExpiresAt;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<MutedWord>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.defs#mutedWordsPref
struct MutedWordsPref
{
    // No unique ptrs as preferences will be copied in UserPreferences()
    std::vector<MutedWord> mItems;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<MutedWordsPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#mutedWordsPref";
};

// app.bsky.actor.defs#labelerPrefItem
struct LabelerPrefItem
{
    QString mDid;
    QJsonObject mJson;

    QJsonObject toJson() const;
    bool operator==(const LabelerPrefItem& other) const { return mDid == other.mDid; }

    using SharedPtr = std::shared_ptr<LabelerPrefItem>;
    static SharedPtr fromJson(const QJsonObject& json);

    struct Hash
    {
        size_t operator()(const LabelerPrefItem& item) const
        {
            return ::std::hash<QString>()(item.mDid);
        }
    };
};

// app.bsky.actor.defs#labelersPref
struct LabelersPref
{
    // No unique ptrs as preferences will be copied in UserPreferences()
    std::unordered_set<LabelerPrefItem, LabelerPrefItem::Hash> mLabelers;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<LabelersPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#labelersPref";
};

// app.bsky.actor.defs#postInteractionSettingsPref
struct PostInteractionSettingsPref
{
    AppBskyFeed::ThreadgateRules mRules;
    bool mDisableEmbedding = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<PostInteractionSettingsPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#postInteractionSettingsPref";
};

// app.bsky.actor.defs#verificationPrefs
struct VerificationPrefs {
    bool mHideBadges = false;
    QJsonObject mJson;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<VerificationPrefs>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "app.bsky.actor.defs#verificationPrefs";
};

// Future preferences will be unknown. We store the json object, such that
// we can send it back unmodified for preference updates.
struct UnknownPref
{
    QString mType;
    QJsonObject mJson;

    QJsonObject toJson() const { return mJson; }

    using SharedPtr = std::shared_ptr<UnknownPref>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "";
};

using PreferenceItem = std::variant<
    AdultContentPref::SharedPtr,
    ContentLabelPref::SharedPtr,
    SavedFeedsPref::SharedPtr,
    SavedFeedsPrefV2::SharedPtr,
    PersonalDetailsPref::SharedPtr,
    FeedViewPref::SharedPtr,
    ThreadViewPref::SharedPtr,
    MutedWordsPref::SharedPtr,
    LabelersPref::SharedPtr,
    PostInteractionSettingsPref::SharedPtr,
    VerificationPrefs::SharedPtr,
    UnknownPref::SharedPtr>;

using PreferenceList = std::vector<PreferenceItem>;

// app.bsky.actor.getPreferences#output
struct GetPreferencesOutput
{
    PreferenceList mPreferences;

    QJsonObject toJson() const;

    using SharedPtr = std::shared_ptr<GetPreferencesOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.searchActors#output
struct SearchActorsOutput
{
    std::optional<QString> mCursor;
    ProfileView::List mActors;

    using SharedPtr = std::shared_ptr<SearchActorsOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.searchActorsTypeahead#output
struct SearchActorsTypeaheadOutput
{
    ProfileViewBasic::List mActors;

    using SharedPtr = std::shared_ptr<SearchActorsTypeaheadOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// app.bsky.actor.getSuggestion#output
struct GetSuggestionsOutput
{
    std::optional<QString> mCursor;
    ProfileView::List mActors;

    using SharedPtr = std::shared_ptr<GetSuggestionsOutput>;
    static SharedPtr fromJson(const QJsonObject& json);
};

struct GetSuggestedFollowsByActor
{
    ProfileView::List mSuggestions;

    using SharedPtr = std::shared_ptr<GetSuggestedFollowsByActor>;
    static SharedPtr fromJson(const QJsonObject& json);
};

}

template<>
std::unordered_map<QString, AppBskyActor::VerifiedStatusEnum> AppBskyActor::VerifiedStatus::sStringToEnumMap;

template<>
std::unordered_map<QString, AppBskyActor::ShowButtonToEnum> AppBskyActor::ShowButtonTo::sStringToEnumMap;

}
