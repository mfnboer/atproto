// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "app_bsky_actor.h"
#include "app_bsky_embed.h"
#include "../xjson.h"
#include <unordered_map>

namespace ATProto {

template<>
std::unordered_map<QString, AppBskyActor::VerifiedStatusEnum> AppBskyActor::VerifiedStatus::sStringToEnumMap = {
    { "valid", AppBskyActor::VerifiedStatusEnum::VALID },
    { "invalid", AppBskyActor::VerifiedStatusEnum::INVALID },
    { "none", AppBskyActor::VerifiedStatusEnum::NONE }
};

template<>
std::unordered_map<QString, AppBskyActor::ShowButtonToEnum> AppBskyActor::ShowButtonTo::sStringToEnumMap {
    { "usersIFollow", AppBskyActor::ShowButtonToEnum::USERS_I_FOLLOW },
    { "everyone", AppBskyActor::ShowButtonToEnum::EVERYONE },
    { "none", AppBskyActor::ShowButtonToEnum::NONE }
};

}

namespace ATProto::AppBskyActor {

AllowIncomingType stringToAllowIncomingType(const QString& str)
{
    static const std::unordered_map<QString, AllowIncomingType> mapping = {
        { "all", AllowIncomingType::ALL },
        { "none", AllowIncomingType::NONE },
        { "following", AllowIncomingType::FOLLOWING }
    };

    const auto it = mapping.find(str);
    if (it != mapping.end())
        return it->second;

    return AllowIncomingType::NONE;
}

QString allowIncomingTypeToString(AllowIncomingType allowIncoming)
{
    static const std::unordered_map<AllowIncomingType, QString> mapping = {
        { AllowIncomingType::ALL, "all" },
        { AllowIncomingType::NONE, "none" },
        { AllowIncomingType::FOLLOWING, "following" }
    };

    const auto it = mapping.find(allowIncoming);
    Q_ASSERT(it != mapping.end());

    if (it == mapping.end())
    {
        qWarning() << "Unknown allow incoming type:" << int(allowIncoming);
        return "none";
    }

    return it->second;
}

AllowSubscriptionsType stringToAllowSubscriptionsType(const QString& str)
{
    static const std::unordered_map<QString, AllowSubscriptionsType> mapping = {
        { "followers", AllowSubscriptionsType::FOLLOWERS },
        { "mutuals", AllowSubscriptionsType::MUTUALS },
        { "none", AllowSubscriptionsType::NONE }
    };

    return stringToEnum(str, mapping, AllowSubscriptionsType::NONE);
}

QString allowSubscriptionsTypeToString(AllowSubscriptionsType allowSubscriptions)
{
    static const std::unordered_map<AllowSubscriptionsType, QString> mapping = {
        { AllowSubscriptionsType::FOLLOWERS, "followers" },
        { AllowSubscriptionsType::MUTUALS, "mutuals" },
        { AllowSubscriptionsType::NONE, "none" }
    };

    return enumToString(allowSubscriptions, mapping, "none");
}

QJsonObject ContentVisibilityDeclaration::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("hideFromAlgorithmicRecommendations", mHideFromAlgorithmicRecommendations);
    return json;
}

ContentVisibilityDeclaration::SharedPtr ContentVisibilityDeclaration::fromJson(const QJsonObject& json)
{
    auto declaration = std::make_shared<ContentVisibilityDeclaration>();
    XJsonObject xjson(json);
    declaration->mHideFromAlgorithmicRecommendations = xjson.getRequiredBool("hideFromAlgorithmicRecommendations");
    declaration->mJson = json;
    return declaration;
}

QJsonObject VerificationView::toJson() const
{
    QJsonObject json;
    json.insert("issuer", mIssuer);
    XJsonObject::insertOptionalJsonValue(json, "displayName", mIssuerDisplayName);
    XJsonObject::insertOptionalJsonValue(json, "handle", mIssuerHandle);
    json.insert("uri", mUri);
    json.insert("isValid", mIsValid);
    json.insert("createdAt", mCreatedAt.toUTC().toString(Qt::ISODateWithMs));
    return json;
}

VerificationView::SharedPtr VerificationView::fromJson(const QJsonObject& json)
{
    auto view = std::make_shared<VerificationView>();
    XJsonObject xjson(json);
    view->mIssuer = xjson.getRequiredString("issuer");
    view->mIssuerDisplayName = xjson.getOptionalString("issuerDisplayName");
    view->mIssuerHandle = xjson.getOptionalString("issuerHandle");
    view->mUri = xjson.getRequiredString("uri");
    view->mIsValid = xjson.getRequiredBool("isValid");
    view->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    return view;
}

QJsonObject VerificationState::toJson() const
{
    QJsonObject json;
    json.insert("verifications", XJsonObject::toJsonArray<VerificationView>(mVerifications));
    json.insert("verifiedStatus", mVerifiedStatus.toString());
    json.insert("trustedVerifierStatus", mTrustedVerifierStatus.toString());
    return json;
}

VerificationState::SharedPtr VerificationState::fromJson(const QJsonObject& json)
{
    auto verificationState = std::make_shared<VerificationState>();
    XJsonObject xjson(json);
    verificationState->mVerifications = xjson.getRequiredVector<VerificationView>("verifications");
    verificationState->mVerifiedStatus = xjson.getRequiredEnum<VerifiedStatus>("verifiedStatus");
    verificationState->mTrustedVerifierStatus = xjson.getRequiredEnum<VerifiedStatus>("trustedVerifierStatus");
    return verificationState;
}

QJsonObject KnownFollowers::toJson() const
{
    QJsonObject json;
    json.insert("count", mCount);
    json.insert("followers", XJsonObject::toJsonArray<ProfileViewBasic>(mFollowers));

    return json;
}

KnownFollowers::SharedPtr KnownFollowers::fromJson(const QJsonObject& json)
{
    auto knownFollowers = std::make_shared<KnownFollowers>();
    XJsonObject xjson(json);
    knownFollowers->mCount = xjson.getRequiredInt("count");
    knownFollowers->mFollowers = xjson.getRequiredVector<ProfileViewBasic>("followers");
    return knownFollowers;
}

QJsonObject ViewerState::toJson() const
{
    QJsonObject json;
    XJsonObject::insertOptionalJsonValue(json, "muted", mMuted, false);
    XJsonObject::insertOptionalJsonValue(json, "mutedOnlyReposts", mMutedOnlyReposts, false);
    XJsonObject::insertOptionalJsonValue(json, "mutedOnlyQuoteposts", mMutedOnlyQuotePosts, false);
    XJsonObject::insertOptionalJsonValue(json, "blockedBy", mBlockedBy, false);
    XJsonObject::insertOptionalJsonValue(json, "blocking", mBlocking);
    XJsonObject::insertOptionalJsonValue(json, "following", mFollowing);
    XJsonObject::insertOptionalJsonValue(json, "followedBy", mFollowedBy);
    XJsonObject::insertOptionalJsonObject<AppBskyGraph::ListViewBasic>(json, "mutedByList", mMutedByList);
    XJsonObject::insertOptionalJsonObject<AppBskyGraph::ListViewBasic>(json, "blockingByList", mBlockingByList);
    XJsonObject::insertOptionalJsonObject<KnownFollowers>(json, "knownFollowers", mKnownFollowers);
    XJsonObject::insertOptionalJsonObject<AppBskyNotification::ActivitySubscription>(json, "activitySubscription", mActivitySubscription);

    return json;
}

ViewerState::SharedPtr ViewerState::fromJson(const QJsonObject& json)
{
    auto viewerState = std::make_shared<ViewerState>();
    XJsonObject xjson(json);
    viewerState->mMuted = xjson.getOptionalBool("muted", false);
    viewerState->mMutedOnlyReposts = xjson.getOptionalBool("mutedOnlyReposts", false);
    viewerState->mMutedOnlyQuotePosts = xjson.getOptionalBool("mutedOnlyQuoteposts", false);
    viewerState->mBlockedBy = xjson.getOptionalBool("blockedBy", false);
    viewerState->mBlocking = xjson.getOptionalString("blocking");
    viewerState->mFollowing = xjson.getOptionalString("following");
    viewerState->mFollowedBy = xjson.getOptionalString("followedBy");
    viewerState->mMutedByList = xjson.getOptionalObject<AppBskyGraph::ListViewBasic>("mutedByList");
    viewerState->mBlockingByList = xjson.getOptionalObject<AppBskyGraph::ListViewBasic>("blockingByList");
    viewerState->mKnownFollowers = xjson.getOptionalObject<KnownFollowers>("knownFollowers");
    viewerState->mActivitySubscription = xjson.getOptionalObject<AppBskyNotification::ActivitySubscription>("activitySubscription");
    return viewerState;
}

ActorStatus stringToActorStatus(const QString& str)
{
    static const std::unordered_map<QString, ActorStatus> mapping = {
        { "app.bsky.actor.status#live", ActorStatus::LIVE },
        { "live", ActorStatus::LIVE } // HACK: seems this is used as well??
    };

    return stringToEnum(str, mapping, ActorStatus::UNKNOWN);
}

QString actorStatusToString(ActorStatus status, const QString& unknown)
{
    static const std::unordered_map<ActorStatus, QString> mapping = {
        { ActorStatus::LIVE, "app.bsky.actor.status#live" }
    };

    return enumToString(status, mapping, unknown);
}

QJsonObject Status::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("status", actorStatusToString(mStatus, mRawStatus));
    XJsonObject::insertOptionalVariant(json, "embed", mEmbed);
    XJsonObject::insertOptionalJsonValue(json, "durationMinutes", mDurationMinutes);
    json.insert("createdAt", mCreatedAt.toUTC().toString(Qt::ISODateWithMs));
    return json;
}

Status::SharedPtr Status::fromJson(const QJsonObject& json)
{
    auto status = std::make_shared<Status>();
    XJsonObject xjson(json);
    status->mRawStatus = xjson.getRequiredString("status");
    status->mStatus = stringToActorStatus(status->mRawStatus);
    status->mEmbed = xjson.getOptionalVariant<AppBskyEmbed::External>("embed");
    status->mDurationMinutes = xjson.getOptionalInt("durationMinutes");
    status->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    status->mJson = json;
    return status;
}

QJsonObject StatusView::toJson() const
{
    QJsonObject json;
    XJsonObject::insertOptionalJsonValue(json, "uri", mUri);
    XJsonObject::insertOptionalJsonValue(json, "cid", mCid);
    json.insert("status", actorStatusToString(mStatus, mRawStatus));
    json.insert("record", mRecord);
    XJsonObject::insertOptionalVariant(json, "embed", mEmbed);
    XJsonObject::insertOptionalArray<ComATProtoLabel::Label>(json, "labels", mLabels);
    XJsonObject::insertOptionalDateTime(json, "expiresAt", mExpiresAt);
    XJsonObject::insertOptionalJsonValue(json, "isActive", mIsActive);
    return json;
}

StatusView::SharedPtr StatusView::fromJson(const QJsonObject& json)
{
    auto view = std::make_shared<StatusView>();
    XJsonObject xjson(json);
    view->mUri = xjson.getOptionalString("uri");
    view->mCid = xjson.getOptionalString("cid");
    view->mRawStatus = xjson.getRequiredString("status");
    view->mStatus = stringToActorStatus(view->mRawStatus);
    view->mRecord = xjson.getRequiredJsonObject("record");
    view->mEmbed = xjson.getOptionalVariant<AppBskyEmbed::ExternalView>("embed");
    ComATProtoLabel::getLabels(view->mLabels, json);
    view->mExpiresAt = xjson.getOptionalDateTime("expiresAt");
    view->mIsActive = xjson.getOptionalBool("isActive");
    return view;
}

QJsonObject ProfileAssociatedChat::toJson() const
{
    QJsonObject json;
    json.insert("allowIncoming", allowIncomingTypeToString(mAllowIncoming));

    if (mAllowGroupInvites)
        json.insert("allowGroupInvites", allowIncomingTypeToString(*mAllowGroupInvites));

    return json;
}

ProfileAssociatedChat::SharedPtr ProfileAssociatedChat::fromJson(const QJsonObject& json)
{
    auto associated = std::make_shared<ProfileAssociatedChat>();
    XJsonObject xjson(json);
    const auto allowIncoming = xjson.getRequiredString("allowIncoming");
    associated->mAllowIncoming = stringToAllowIncomingType(allowIncoming);
    const auto allowGroup = xjson.getOptionalString("allowGroupInvites");

    if (allowGroup)
        associated->mAllowGroupInvites = stringToAllowIncomingType(*allowGroup);

    return associated;
}

QJsonObject ProfileAssociatedActivitySubscription::toJson() const
{
    QJsonObject json;
    json.insert("allowSubscriptions", allowSubscriptionsTypeToString(mAllowSubscriptions));

    return json;
}

ProfileAssociatedActivitySubscription::SharedPtr ProfileAssociatedActivitySubscription::fromJson(const QJsonObject& json)
{
    auto associated = std::make_shared<ProfileAssociatedActivitySubscription>();
    XJsonObject xjson(json);
    const auto allowSubscriptions = xjson.getRequiredString("allowSubscriptions");
    associated->mAllowSubscriptions = stringToAllowSubscriptionsType(allowSubscriptions);
    return associated;
}

QJsonObject ProfileAssociatedGerm::toJson() const
{
    QJsonObject json;
    json.insert("messageMeUrl", mMessageMeUrl);
    json.insert("showButtonTo", mShowButtonTo.toString());
    return json;
}

ProfileAssociatedGerm::SharedPtr ProfileAssociatedGerm::fromJson(const QJsonObject& json)
{
    auto germ = std::make_shared<ProfileAssociatedGerm>();
    XJsonObject xjson(json);
    germ->mMessageMeUrl = xjson.getRequiredString("messageMeUrl");
    germ->mShowButtonTo = xjson.getRequiredEnum<ShowButtonTo>("showButtonTo");
    return germ;
}

QJsonObject ProfileAssociated::toJson() const
{
    QJsonObject json;
    XJsonObject::insertOptionalJsonValue<int>(json, "lists", mLists, 0);
    XJsonObject::insertOptionalJsonValue<int>(json, "feedgens", mFeeds, 0);
    XJsonObject::insertOptionalJsonValue<int>(json, "starterPacks", mStarterPacks, 0);
    XJsonObject::insertOptionalJsonValue<bool>(json, "labeler", mLabeler, false);
    XJsonObject::insertOptionalJsonObject<ProfileAssociatedChat>(json, "chat", mChat);
    XJsonObject::insertOptionalJsonObject<ProfileAssociatedActivitySubscription>(json, "activitySubscription", mActivitySubscription);
    XJsonObject::insertOptionalJsonObject<ProfileAssociatedGerm>(json, "germ", mGerm);

    return json;
}

ProfileAssociated::SharedPtr ProfileAssociated::fromJson(const QJsonObject& json)
{
    auto associated = std::make_shared<ProfileAssociated>();
    XJsonObject xjson(json);
    associated->mLists = xjson.getOptionalInt("lists", 0);
    associated->mFeeds = xjson.getOptionalInt("feedgens", 0);
    associated->mStarterPacks = xjson.getOptionalInt("starterPacks", 0);
    associated->mLabeler = xjson.getOptionalBool("labeler", false);
    associated->mChat = xjson.getOptionalObject<ProfileAssociatedChat>("chat");
    associated->mActivitySubscription = xjson.getOptionalObject<ProfileAssociatedActivitySubscription>("activitySubscription");
    associated->mGerm = xjson.getOptionalObject<ProfileAssociatedGerm>("germ");

    return associated;
}

QJsonObject ProfileLinkView::toJson() const
{
    QJsonObject json;
    json.insert("uri", mUri);
    json.insert("cid", mCid);
    json.insert("url", mUrl);
    XJsonObject::insertOptionalJsonValue(json, "title", mTitle);
    XJsonObject::insertOptionalJsonValue(json, "icon", mIcon);
    XJsonObject::insertOptionalArray<ComATProtoLabel::Label>(json, "labels", mLabels);
    return json;
}

ProfileLinkView::SharedPtr ProfileLinkView::fromJson(const QJsonObject& json)
{
    XJsonObject xjson(json);
    auto view = std::make_shared<ProfileLinkView>();
    view->mUri = xjson.getRequiredString("uri");
    view->mCid = xjson.getRequiredString("cid");
    view->mUrl = xjson.getRequiredString("url");
    view->mTitle = xjson.getOptionalString("title");
    view->mIcon = xjson.getOptionalString("icon");
    ComATProtoLabel::getLabels(view->mLabels, json);
    return view;
}

QJsonObject ProfileViewBasic::toJson() const
{
    QJsonObject json;
    json.insert("did", mDid);
    json.insert("handle", mHandle);
    XJsonObject::insertOptionalJsonValue(json, "displayName", mDisplayName);
    XJsonObject::insertOptionalJsonValue(json, "pronouns", mPronouns);
    XJsonObject::insertOptionalJsonValue(json, "avatar", mAvatar);
    XJsonObject::insertOptionalJsonObject<ProfileAssociated>(json, "associated", mAssociated);
    XJsonObject::insertOptionalJsonObject<ViewerState>(json, "viewer", mViewer);
    XJsonObject::insertOptionalArray<ComATProtoLabel::Label>(json, "labels", mLabels);
    XJsonObject::insertOptionalDateTime(json, "createdAt", mCreatedAt);
    XJsonObject::insertOptionalJsonObject<VerificationState>(json, "verification", mVerification);
    XJsonObject::insertOptionalJsonObject<StatusView>(json, "status", mStatus);
    return json;
}

ProfileViewBasic::SharedPtr ProfileViewBasic::fromJson(const QJsonObject& json)
{
    XJsonObject root(json);
    auto profileViewBasic = std::make_shared<ProfileViewBasic>();
    profileViewBasic->mDid = root.getRequiredString("did");
    profileViewBasic->mHandle = root.getRequiredString("handle");
    profileViewBasic->mDisplayName = root.getOptionalString("displayName");
    profileViewBasic->mPronouns = root.getOptionalString("pronouns");
    profileViewBasic->mAvatar = root.getOptionalString("avatar");
    profileViewBasic->mAssociated = root.getOptionalObject<ProfileAssociated>("associated");
    profileViewBasic->mViewer = root.getOptionalObject<ViewerState>("viewer");
    ComATProtoLabel::getLabels(profileViewBasic->mLabels, json);
    profileViewBasic->mCreatedAt = root.getOptionalDateTime("createdAt");
    profileViewBasic->mVerification = root.getOptionalObject<VerificationState>("verification");
    profileViewBasic->mStatus = root.getOptionalObject<StatusView>("status");
    return profileViewBasic;
}

QJsonObject ProfileView::toJson() const
{
    QJsonObject json;
    json.insert("did", mDid);
    json.insert("handle", mHandle);
    XJsonObject::insertOptionalJsonValue(json, "displayName", mDisplayName);
    XJsonObject::insertOptionalJsonValue(json, "pronouns", mPronouns);
    XJsonObject::insertOptionalJsonValue(json, "avatar", mAvatar);
    XJsonObject::insertOptionalJsonValue(json, "description", mDescription);
    return json;
}

ProfileView::SharedPtr ProfileView::fromJson(const QJsonObject& json)
{
    XJsonObject root(json);
    auto profile = std::make_shared<ProfileView>();
    profile->mDid = root.getRequiredString("did");
    profile->mHandle = root.getRequiredString("handle");
    profile->mDisplayName = root.getOptionalString("displayName");
    profile->mPronouns = root.getOptionalString("pronouns");
    profile->mAvatar = root.getOptionalString("avatar");
    profile->mAssociated = root.getOptionalObject<ProfileAssociated>("associated");
    profile->mDescription = root.getOptionalString("description");
    profile->mIndexedAt = root.getOptionalDateTime("indexedAt");
    profile->mCreatedAt = root.getOptionalDateTime("createdAt");
    profile->mViewer = root.getOptionalObject<ViewerState>("viewer");
    ComATProtoLabel::getLabels(profile->mLabels, json);
    profile->mVerification = root.getOptionalObject<VerificationState>("verification");
    profile->mStatus = root.getOptionalObject<StatusView>("status");
    return profile;
}

ProfileViewDetailed::SharedPtr ProfileViewDetailed::fromJson(const QJsonObject& json)
{
    XJsonObject root(json);
    auto profile = std::make_shared<ProfileViewDetailed>();
    profile->mDid = root.getRequiredString("did");
    profile->mHandle = root.getRequiredString("handle");
    profile->mDisplayName = root.getOptionalString("displayName");
    profile->mPronouns = root.getOptionalString("pronouns");
    profile->mAvatar = root.getOptionalString("avatar");
    profile->mBanner = root.getOptionalString("banner");
    profile->mDescription = root.getOptionalString("description");
    profile->mFollowersCount = root.getOptionalInt("followersCount", 0);
    profile->mFollowsCount = root.getOptionalInt("followsCount", 0);
    profile->mPostsCount = root.getOptionalInt("postsCount", 0);
    profile->mAssociated = root.getOptionalObject<ProfileAssociated>("associated");
    profile->mIndexedAt = root.getOptionalDateTime("indexedAt");
    profile->mCreatedAt = root.getOptionalDateTime("createdAt");
    profile->mViewer = root.getOptionalObject<ViewerState>("viewer");
    ComATProtoLabel::getLabels(profile->mLabels, json);
    profile->mPinnedPost = root.getOptionalObject<ComATProtoRepo::StrongRef>("pinnedPost");
    profile->mLinks = root.getOptionalVector<ProfileLinkView>("links");
    profile->mVerification = root.getOptionalObject<VerificationState>("verification");
    profile->mStatus = root.getOptionalObject<StatusView>("status");
    return profile;
}

GetProfilesOutput::SharedPtr GetProfilesOutput::fromJson(const QJsonObject& json)
{
    XJsonObject xjson(json);
    auto output = std::make_shared<GetProfilesOutput>();
    output->mProfiles = xjson.getRequiredVector<ProfileViewDetailed>("profiles");
    return output;
}

QJsonObject Link::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("url", mUrl);
    XJsonObject::insertOptionalJsonValue(json, "title", mTitle);
    XJsonObject::insertOptionalJsonObject<Blob>(json, "icon", mIcon);
    json.insert("createdAt", mCreatedAt.toUTC().toString(Qt::ISODateWithMs));
    XJsonObject::insertOptionalVariant(json, "labels", mLabels);
    return json;
}

Link::SharedPtr Link::fromJson(const QJsonObject& json)
{
    auto link = std::make_shared<Link>();
    XJsonObject xjson(json);
    link->mJson = json;
    link->mUrl = xjson.getRequiredString("url");
    link->mTitle = xjson.getOptionalString("title");
    link->mIcon = xjson.getOptionalObject<Blob>("icon");
    link->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    link->mLabels = xjson.getOptionalVariant<ComATProtoLabel::SelfLabels, UnknownVariant>("labels");
    return link;
}

QJsonObject Profile::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    XJsonObject::insertOptionalJsonValue(json, "displayName", mDisplayName);
    XJsonObject::insertOptionalJsonValue(json, "description", mDescription);
    XJsonObject::insertOptionalJsonValue(json, "pronouns", mPronouns);
    XJsonObject::insertOptionalJsonObject<Blob>(json, "avatar", mAvatar);
    XJsonObject::insertOptionalJsonObject<Blob>(json, "banner", mBanner);
    XJsonObject::insertOptionalVariant(json, "labels", mLabels);
    XJsonObject::insertOptionalJsonObject<ComATProtoRepo::StrongRef>(json, "joinedViaStarterPack", mJoinedViaStarterPack);
    XJsonObject::insertOptionalJsonObject<ComATProtoRepo::StrongRef>(json, "pinnedPost", mPinndedPost);
    XJsonObject::insertOptionalArray<ComATProtoRepo::StrongRef>(json, "links", mLinks);
    XJsonObject::insertOptionalDateTime(json, "createdAt", mCreatedAt);
    return json;
}

Profile::SharedPtr Profile::fromJson(const QJsonObject& json)
{
    auto profile = std::make_shared<Profile>();
    XJsonObject xjson(json);
    profile->mJson = json;
    profile->mDisplayName = xjson.getOptionalString("displayName");
    profile->mDescription = xjson.getOptionalString("description");
    profile->mPronouns = xjson.getOptionalString("pronouns");
    profile->mAvatar = xjson.getOptionalObject<Blob>("avatar");
    profile->mBanner = xjson.getOptionalObject<Blob>("banner");
    profile->mLabels = xjson.getOptionalVariant<ComATProtoLabel::SelfLabels, UnknownVariant>("labels");
    profile->mJoinedViaStarterPack = xjson.getOptionalObject<ComATProtoRepo::StrongRef>("joinedViaStarterPack");
    profile->mPinndedPost = xjson.getOptionalObject<ComATProtoRepo::StrongRef>("pinnedPost");
    profile->mLinks = xjson.getOptionalVector<ComATProtoRepo::StrongRef>("links");
    profile->mCreatedAt = xjson.getOptionalDateTime("createdAt");
    return profile;
}

QJsonObject AdultContentPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("enabled", mEnabled);
    return json;
}

AdultContentPref::SharedPtr AdultContentPref::fromJson(const QJsonObject& json)
{
    auto adultPref = std::make_shared<AdultContentPref>();
    XJsonObject xjson(json);
    adultPref->mEnabled = xjson.getRequiredBool("enabled");
    adultPref->mJson = json;
    return adultPref;
}

ContentLabelPref::Visibility ContentLabelPref::stringToVisibility(const QString& str)
{
    static const std::unordered_map<QString, Visibility> mapping = {
        { "show", Visibility::SHOW },
        { "ignore", Visibility::SHOW },
        { "warn", Visibility::WARN },
        { "hide", Visibility::HIDE }
    };

    const auto it = mapping.find(str);
    if (it != mapping.end())
        return it->second;

    qWarning() << "Unknown content label pref visibility:" << str;
    return Visibility::UNKNOWN;
}

QString ContentLabelPref::visibilityToString(Visibility visibility, const QString& unknown)
{
    static const std::unordered_map<Visibility, QString> mapping = {
        { Visibility::SHOW, "ignore" },
        { Visibility::WARN, "warn" },
        { Visibility::HIDE, "hide" }
    };

    const auto it = mapping.find(visibility);
    Q_ASSERT(it != mapping.end());

    if (it == mapping.end())
    {
        qWarning() << "Unknown visibility:" << int(visibility);
        return unknown;
    }

    return it->second;
}

QJsonObject ContentLabelPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    XJsonObject::insertOptionalJsonValue(json, "labelerDid", mLabelerDid);
    json.insert("label", mLabel);
    json.insert("visibility", visibilityToString(mVisibility, mRawVisibility));
    return json;
}

ContentLabelPref::SharedPtr ContentLabelPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<ContentLabelPref>();
    XJsonObject xjson(json);
    pref->mLabelerDid = xjson.getOptionalString("labelerDid");
    pref->mLabel = xjson.getRequiredString("label");
    pref->mRawVisibility = xjson.getRequiredString("visibility");
    pref->mVisibility = stringToVisibility(pref->mRawVisibility);
    pref->mJson = json;
    return pref;
}

QJsonObject SavedFeedsPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("pinned", XJsonObject::toJsonArray(mPinned));
    json.insert("saved", XJsonObject::toJsonArray(mSaved));
    return json;
}

SavedFeedsPref::SharedPtr SavedFeedsPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<SavedFeedsPref>();
    XJsonObject xjson(json);
    pref->mPinned = xjson.getRequiredStringVector("pinned");
    pref->mSaved = xjson.getRequiredStringVector("saved");
    pref->mJson = json;
    return pref;
}

SavedFeedType stringToSavedFeedType(const QString& str)
{
    static const std::unordered_map<QString, SavedFeedType> mapping = {
        { "feed", SavedFeedType::FEED },
        { "list", SavedFeedType::LIST },
        { "timeline", SavedFeedType::TIMELINE }
    };

    return stringToEnum(str, mapping, SavedFeedType::UNKNOWN);
}

QString savedFeedTypeToString(SavedFeedType savedFeedType, const QString& unknown)
{
    static const std::unordered_map<SavedFeedType, QString> mapping = {
        { SavedFeedType::FEED, "feed" },
        { SavedFeedType::LIST, "list" },
        { SavedFeedType::TIMELINE, "timeline" }
    };

    return enumToString(savedFeedType, mapping, unknown);
}

QJsonObject SavedFeed::toJson() const
{
    QJsonObject json(mJson);
    json.insert("id", mId);
    json.insert("type", savedFeedTypeToString(mType, mRawType));
    json.insert("value", mValue);
    json.insert("pinned", mPinned);
    return json;
}

SavedFeed::SharedPtr SavedFeed::fromJson(const QJsonObject& json)
{
    auto savedFeed = std::make_shared<SavedFeed>();
    const XJsonObject xjson(json);
    savedFeed->mId = xjson.getRequiredString("id");
    savedFeed->mRawType = xjson.getRequiredString("type");
    savedFeed->mType = stringToSavedFeedType(savedFeed->mRawType);
    savedFeed->mValue = xjson.getRequiredString("value");
    savedFeed->mPinned = xjson.getRequiredBool("pinned");
    savedFeed->mJson = json;
    return savedFeed;
}

QJsonObject SavedFeedsPrefV2::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("items", XJsonObject::toJsonArray<SavedFeed>(mItems));
    return json;
}

SavedFeedsPrefV2::SharedPtr SavedFeedsPrefV2::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<SavedFeedsPrefV2>();
    const XJsonObject xjson(json);
    pref->mItems = xjson.getRequiredVector<SavedFeed>("items");
    pref->mJson = json;
    return pref;
}

QJsonObject PersonalDetailsPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    XJsonObject::insertOptionalDateTime(json, "birthDate", mBirthDate);
    return json;
}

PersonalDetailsPref::SharedPtr PersonalDetailsPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<PersonalDetailsPref>();
    XJsonObject xjson(json);
    pref->mBirthDate = xjson.getOptionalDateTime("birthDate");
    pref->mJson = json;
    return pref;
}

QJsonObject FeedViewPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("feed", mFeed);
    json.insert("hideReplies", mHideReplies);
    json.insert("hideRepliesByUnfollowed", mHideRepliesByUnfollowed);
    json.insert("hideRepliesByLikeCount", mHideRepliesByLikeCount);
    json.insert("hideReposts", mHideReposts);
    json.insert("hideQuotePosts", mHideQuotePosts);
    return json;
}

FeedViewPref::SharedPtr FeedViewPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<FeedViewPref>();
    XJsonObject xjson(json);
    pref->mFeed = xjson.getRequiredString("feed");
    pref->mHideReplies = xjson.getOptionalBool("hideReplies", false);
    pref->mHideRepliesByUnfollowed = xjson.getOptionalBool("hideRepliesByUnfollowed", true);
    pref->mHideRepliesByLikeCount = xjson.getOptionalInt("hideRepliesByLikeCount", 0);
    pref->mHideReposts = xjson.getOptionalBool("hideReposts", false);
    pref->mHideQuotePosts = xjson.getOptionalBool("hideQuotePosts", false);
    pref->mJson = json;
    return pref;
}

QJsonObject ThreadViewPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    XJsonObject::insertOptionalJsonValue(json, "sort", mSort);
    json.insert("prioritizeFollowedUsers", mPrioritizeFollowedUsers);
    return json;
}

ThreadViewPref::SharedPtr ThreadViewPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<ThreadViewPref>();
    XJsonObject xjson(json);
    pref->mSort = xjson.getOptionalString("sort");
    pref->mPrioritizeFollowedUsers = xjson.getOptionalBool("prioritizeFollowedUsers", false);
    pref->mJson = json;
    return pref;
}

MutedWordTarget stringToMutedWordTarget(const QString& str)
{
    static const std::unordered_map<QString, MutedWordTarget> mapping = {
        { "content", MutedWordTarget::CONTENT },
        { "tag", MutedWordTarget::TAG }
    };

    const auto it = mapping.find(str);
    if (it != mapping.end())
        return it->second;

    qDebug() << "Unknown muted word target:" << str;
    return MutedWordTarget::UNKNOWN;
}

QString mutedWordTargetToString(MutedWordTarget target)
{
    static const std::unordered_map<MutedWordTarget, QString> mapping = {
        { MutedWordTarget::CONTENT, "content" },
        { MutedWordTarget::TAG, "tag" }
    };

    const auto it = mapping.find(target);
    if (it != mapping.end())
        return it->second;

    qDebug() << "Unknown muted word target:" << (int)target;
    return {};
}

ActorTarget stringToActorTarget(const QString& str)
{
    static const std::unordered_map<QString, ActorTarget> mapping = {
        { "all", ActorTarget::ALL },
        { "exclude-following", ActorTarget::EXCLUDE_FOLLOWING }
    };

    const auto it = mapping.find(str);
    if (it != mapping.end())
        return it->second;

    qDebug() << "Unknown actor target:" << str;
    return ActorTarget::UNKNOWN;
}

QString actorTargetToString(ActorTarget target)
{
    static const std::unordered_map<ActorTarget, QString> mapping = {
        { ActorTarget::ALL, "all" },
        { ActorTarget::EXCLUDE_FOLLOWING, "exclude-following" }
    };

    const auto it = mapping.find(target);
    if (it != mapping.end())
        return it->second;

    qDebug() << "Unknown actor target:" << (int)target;
    return {};
}

QJsonObject MutedWord::toJson() const
{
    QJsonObject json(mJson);
    json.insert("value", mValue);
    std::vector<QString> targets;

    for (const auto& target : mTargets)
    {
        const auto tgtString = mutedWordTargetToString(target.mTarget);
        targets.push_back(!tgtString.isEmpty() ? tgtString : target.mRawTarget);
    }

    json.insert("targets", XJsonObject::toJsonArray(targets));

    if (mActorTarget != ActorTarget::ALL)
    {
        const auto actorTgtString = actorTargetToString(mActorTarget);
        json.insert("actorTarget", !actorTgtString.isEmpty() ? actorTgtString : mRawActorTarget);
    }
    else
    {
        json.remove("actorTarget");
    }

    XJsonObject::insertOptionalDateTime(json, "expiresAt", mExpiresAt);
    return json;
}

MutedWord::SharedPtr MutedWord::fromJson(const QJsonObject& json)
{
    auto mutedWord = std::make_shared<MutedWord>();
    const XJsonObject xjson(json);
    mutedWord->mValue = xjson.getRequiredString("value");
    const auto targets = xjson.getRequiredStringVector("targets");

    for (const auto& targetString : targets)
    {
        Target target;
        target.mTarget = stringToMutedWordTarget(targetString);
        target.mRawTarget = targetString;
        mutedWord->mTargets.push_back(target);
    }

    mutedWord->mRawActorTarget = xjson.getOptionalString("actorTarget", mutedWord->mRawActorTarget);
    mutedWord->mActorTarget = stringToActorTarget(mutedWord->mRawActorTarget);
    mutedWord->mExpiresAt = xjson.getOptionalDateTime("expiresAt");

    mutedWord->mJson = json;
    return mutedWord;
}

QJsonObject MutedWordsPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    QJsonArray jsonArray;

    for (const auto& item : mItems)
        jsonArray.push_back(item.toJson());

    json.insert("items", jsonArray);
    return json;
}

MutedWordsPref::SharedPtr MutedWordsPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<MutedWordsPref>();
    const XJsonObject xjson(json);
    auto items = xjson.getRequiredVector<MutedWord>("items");
    pref->mItems.reserve(items.size());

    for (auto& item : items)
        pref->mItems.push_back(std::move(*item));

    pref->mJson = json;
    return pref;
}

QJsonObject LabelerPrefItem::toJson() const
{
    QJsonObject json(mJson);
    json.insert("did", mDid);
    return json;
}

LabelerPrefItem::SharedPtr LabelerPrefItem::fromJson(const QJsonObject& json)
{
    auto item = std::make_shared<LabelerPrefItem>();
    const XJsonObject xjson(json);
    item->mDid = xjson.getRequiredString("did");
    item->mJson = json;
    return item;
}

QJsonObject LabelersPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);

    QJsonArray jsonArray;

    for (const auto& labeler : mLabelers)
        jsonArray.push_back(labeler.toJson());

    json.insert("labelers", jsonArray);
    return json;
}

LabelersPref::SharedPtr LabelersPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<LabelersPref>();
    const XJsonObject xjson(json);
    auto labelers = xjson.getOptionalVector<LabelerPrefItem>("labelers");

    for (auto& labeler : labelers)
        pref->mLabelers.insert(std::move(*labeler));

    pref->mJson = json;
    return pref;
}

QJsonObject PostInteractionSettingsPref::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);

    QJsonArray allowArray = mRules.toJson();

    if (!allowArray.isEmpty() || mRules.mAllowNobody)
        json.insert("threadgateAllowRules", allowArray);

    AppBskyFeed::PostgateEmbeddingRules::insertDisableEmbedding(json, "postgateEmbeddingRules", mDisableEmbedding);
    return json;
}

PostInteractionSettingsPref::SharedPtr PostInteractionSettingsPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<PostInteractionSettingsPref>();
    const XJsonObject xjson(json);
    const auto allowArray = xjson.getOptionalArray("threadgateAllowRules");

    if (allowArray)
    {
        const auto rules = AppBskyFeed::ThreadgateRules::fromJson(*allowArray);
        pref->mRules = *rules;
        pref->mRules.mAllowNobody = allowArray->empty();
    }

    pref->mDisableEmbedding = AppBskyFeed::PostgateEmbeddingRules::getDisableEmbedding(json, "postgateEmbeddingRules");
    pref->mJson = json;
    return pref;
}

QJsonObject VerificationPrefs::toJson() const
{
    QJsonObject json(mJson);
    json.insert("$type", TYPE);
    json.insert("hideBadges", mHideBadges);
    return json;
}

VerificationPrefs::SharedPtr VerificationPrefs::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<VerificationPrefs>();
    const XJsonObject xjson(json);
    pref->mHideBadges = xjson.getOptionalBool("hideBadges", false);
    return pref;
}

UnknownPref::SharedPtr UnknownPref::fromJson(const QJsonObject& json)
{
    auto pref = std::make_shared<UnknownPref>();
    XJsonObject xjson(json);
    pref->mType = xjson.getRequiredString("$type");
    pref->mJson = json;
    return pref;
}

QJsonObject GetPreferencesOutput::toJson() const
{
    QJsonObject json;
    json.insert("preferences", XJsonObject::toVariantJsonArray(mPreferences));
    return json;
}

GetPreferencesOutput::SharedPtr GetPreferencesOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<GetPreferencesOutput>();
    const XJsonObject xjson(json);
    output->mPreferences =xjson.getRequiredVariantList<
        AdultContentPref,
        ContentLabelPref,
        SavedFeedsPref,
        SavedFeedsPrefV2,
        PersonalDetailsPref,
        FeedViewPref,
        ThreadViewPref,
        MutedWordsPref,
        LabelersPref,
        PostInteractionSettingsPref,
        VerificationPrefs,
        UnknownPref>("preferences");

    return output;
}

SearchActorsOutput::SharedPtr SearchActorsOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<SearchActorsOutput>();
    const XJsonObject xjson(json);
    output->mCursor = xjson.getOptionalString("cursor");
    output->mActors = xjson.getRequiredVector<ProfileView>("actors");
    return output;
}

SearchActorsTypeaheadOutput::SharedPtr SearchActorsTypeaheadOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<SearchActorsTypeaheadOutput>();
    const XJsonObject xjson(json);
    output->mActors = xjson.getRequiredVector<ProfileViewBasic>("actors");
    return output;
}

GetSuggestionsOutput::SharedPtr GetSuggestionsOutput::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<GetSuggestionsOutput>();
    const XJsonObject xjson(json);
    output->mCursor = xjson.getOptionalString("cursor");
    output->mActors = xjson.getRequiredVector<ProfileView>("actors");
    return output;
}

GetSuggestedFollowsByActor::SharedPtr GetSuggestedFollowsByActor::fromJson(const QJsonObject& json)
{
    auto output = std::make_shared<GetSuggestedFollowsByActor>();
    const XJsonObject xjson(json);
    output->mSuggestions = xjson.getRequiredVector<ProfileView>("suggestions");
    return output;
}

}
