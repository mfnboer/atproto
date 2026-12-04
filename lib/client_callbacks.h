// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "user_preferences.h"
#include "lexicon/app_bsky_actor.h"
#include "lexicon/app_bsky_bookmark.h"
#include "lexicon/app_bsky_draft.h"
#include "lexicon/app_bsky_feed.h"
#include "lexicon/app_bsky_graph.h"
#include "lexicon/app_bsky_labeler.h"
#include "lexicon/app_bsky_notification.h"
#include "lexicon/app_bsky_unspecced.h"
#include "lexicon/app_bsky_video.h"
#include "lexicon/chat_bsky_convo.h"
#include "lexicon/chat_bsky_group.h"
#include "lexicon/chat_bsky_notification.h"
#include "lexicon/com_atproto_identity.h"
#include "lexicon/com_atproto_repo.h"
#include "lexicon/com_atproto_server.h"
#include "lexicon/tools_ozone_inbox.h"

namespace ATProto::ClientCallbacks {

using GetBlobSuccessCb = std::function<void(const QByteArray& bytes, const QString& contentType)>;
using UploadBlobSuccessCb = std::function<void(Blob::SharedPtr)>;
using UnreadCountSuccessCb = std::function<void(int)>;

// app.bsky.actor
using GetProfileSuccessCb = std::function<void(AppBskyActor::ProfileViewDetailed::SharedPtr)>;
using GetProfilesSuccessCb = std::function<void(AppBskyActor::GetProfilesOutput::SharedPtr)>;
using GetSuggestionsSuccessCb = std::function<void(AppBskyActor::GetSuggestionsOutput::SharedPtr)>;
using GetSuggestedFollowsSuccessCb = std::function<void(AppBskyActor::GetSuggestedFollowsByActor::SharedPtr)>;
using SearchActorsSuccessCb = std::function<void(AppBskyActor::SearchActorsOutput::SharedPtr)>;
using SearchActorsTypeaheadSuccessCb = std::function<void(AppBskyActor::SearchActorsTypeaheadOutput::SharedPtr)>;
using UserPrefsSuccessCb = std::function<void(UserPreferences)>;

// app.bsky.bookmark
using GetBookmarksSuccessCb = std::function<void(AppBskyBookmark::GetBookmarksOutput::SharedPtr)>;

// app.bsky.draft
using CreateDraftSuccessCb = std::function<void(AppBskyDraft::CreateDraftOutput::SharedPtr)>;
using GetDraftsSuccessCb = std::function<void(AppBskyDraft::GetDraftsOutput::SharedPtr)>;

// app.bsky.embed
using GetEmbedExternalViewCb = std::function<void(AppBskyEmbed::GetEmbedExternalViewOutput::SharedPtr)>;

// app.bsky.feed
using GetActorFeedsSuccessCb = std::function<void(AppBskyFeed::GetActorFeedsOutput::SharedPtr)>;
using GetAuthorFeedSuccessCb = std::function<void(AppBskyFeed::OutputFeed::SharedPtr)>;
using GetActorLikesSuccessCb = std::function<void(AppBskyFeed::OutputFeed::SharedPtr)>;
using GetFeedSuccessCb = std::function<void(AppBskyFeed::OutputFeed::SharedPtr)>;
using GetFeedGeneratorSuccessCb = std::function<void(AppBskyFeed::GetFeedGeneratorOutput::SharedPtr)>;
using GetFeedGeneratorsSuccessCb = std::function<void(AppBskyFeed::GetFeedGeneratorsOutput::SharedPtr)>;
using GetLikesSuccessCb = std::function<void(AppBskyFeed::GetLikesOutput::SharedPtr)>;
using GetPostsSuccessCb = std::function<void(AppBskyFeed::GetPostsOutput::SharedPtr)>;
using GetPostThreadSuccessCb = std::function<void(AppBskyFeed::PostThread::SharedPtr)>;
using GetPostVersionsSuccessCb = std::function<void(AppBskyFeed::GetPostVersionsOutput::SharedPtr)>;
using GetQuotesSuccessCb = std::function<void(AppBskyFeed::GetQuotesOutput::SharedPtr)>;
using GetRepostedBySuccessCb = std::function<void(AppBskyFeed::GetRepostedByOutput::SharedPtr)>;
using GetTimelineSuccessCb = std::function<void(AppBskyFeed::OutputFeed::SharedPtr)>;
using SearchPostsSuccessCb = std::function<void(AppBskyFeed::SearchPostsOutput::SharedPtr)>;
using SearchPostsV2SuccessCb = std::function<void(AppBskyFeed::SearchPostsV2Output::SharedPtr)>;

// app.bsky.graph
using GetBlocksSuccessCb = std::function<void(AppBskyGraph::GetBlocksOutput::SharedPtr)>;
using GetFollowersSuccessCb = std::function<void(AppBskyGraph::GetFollowersOutput::SharedPtr)>;
using GetFollowsSuccessCb = std::function<void(AppBskyGraph::GetFollowsOutput::SharedPtr)>;
using GetListSuccessCb = std::function<void(AppBskyGraph::GetListOutput::SharedPtr)>;
using GetListsSuccessCb = std::function<void(AppBskyGraph::GetListsOutput::SharedPtr)>;
using GetListsWithMembershipSuccessCb = std::function<void(AppBskyGraph::GetListsWithMembershipOutput::SharedPtr)>;
using GetMutesSuccessCb = std::function<void(AppBskyGraph::GetMutesOutput::SharedPtr)>;
using GetStarterPackSuccessCb = std::function<void(AppBskyGraph::GetStarterPackOutput::SharedPtr)>;
using GetStarterPacksSuccessCb = std::function<void(AppBskyGraph::GetStarterPacksOutput::SharedPtr)>;
using GetStarterPacksWithMembershipSuccessCb = std::function<void(AppBskyGraph::GetStarterPacksWithMembershipOutput::SharedPtr)>;
using SearchStaterPacksV2SuccessCb = std::function<void(AppBskyGraph::SearchStarterPacksV2Output::SharedPtr)>;

// app.bsky.labeler
using GetServicesSuccessCb = std::function<void(AppBskyLabeler::GetServicesOutput::SharedPtr)>;

// app.bsky.notification
using ActivitySubscriptionSuccessCb = std::function<void(AppBskyNotification::SubjectActivitySubscription::SharedPtr)>;
using ListActivitySubscriptionsSuccessCb = std::function<void(AppBskyNotification::ListActivitySubscriptionsOutput::SharedPtr)>;
using NotificationPreferencesSuccessCb = std::function<void(AppBskyNotification::GetPreferencesOutput::SharedPtr)>;
using NotificationsSuccessCb = std::function<void(AppBskyNotification::ListNotificationsOutput::SharedPtr)>;

// app.bsky.unspecced
using GetPopularFeedGeneratorsSuccessCb = std::function<void(AppBskyUnspecced::GetPopularFeedGeneratorsOutput::SharedPtr)>;
using GetSuggestedStarterPacksCb = std::function<void(AppBskyUnspecced::GetSuggestedStarterPacksOutput::SharedPtr)>;
using GetTrendsSuccessCb = std::function<void(AppBskyUnspecced::GetTrendsOutput::SharedPtr)>;

// app.bsky.video
using GetVideoUploadLimitsCb = std::function<void(AppBskyVideo::GetUploadLimitsOutput::SharedPtr)>;
using VideoAbortUploadOutputCb = std::function<void(AppBskyVideo::AbortUploadOutput::SharedPtr)>;
using VideoFinishUploadOutputCb = std::function<void(AppBskyVideo::FinishUploadOutput::SharedPtr)>;
using VideoJobStatusOutputCb = std::function<void(AppBskyVideo::JobStatusOutput::SharedPtr)>;
using VideoStartUploadOputCb = std::function<void(AppBskyVideo::StartUploadOutput::SharedPtr, QString serviceAuthToken)>;
using VideoUploadOutputCb = std::function<void(AppBskyVideo::JobStatus::SharedPtr)>;
using VideoUploadPartOutputCb = std::function<void(AppBskyVideo::UploadPartOutput::SharedPtr)>;

// chat.bsky.convo
using AcceptConvoSuccessCb = std::function<void(ChatBskyConvo::AcceptConvoOutput::SharedPtr)>;
using ConvoAvailabilitySuccessCb = std::function<void(ChatBskyConvo::ConvoAvailabilityOuput::SharedPtr)>;
using ConvoSuccessCb = std::function<void(ChatBskyConvo::ConvoOutput::SharedPtr)>;
using ConvoListSuccessCb = std::function<void(ChatBskyConvo::ConvoListOutput::SharedPtr)>;
using ConvoLogSuccessCb = std::function<void(ChatBskyConvo::LogOutput::SharedPtr)>;
using ConvoRequestListSuccessCb = std::function<void(ChatBskyConvo::ConvoRequestListOutput::SharedPtr)>;
using ConvoUnreadCountsSuccessCb  = std::function<void(ChatBskyConvo::ConvoUnreadCountsOutput::SharedPtr)>;
using DeleteMessageSuccessCb = std::function<void(ChatBskyConvo::DeletedMessageView::SharedPtr)>;
using GetConvoMembersSuccessCb = std::function<void(ChatBskyConvo::GetConvoMembersOutput::SharedPtr)>;
using GetMessagesSuccessCb = std::function<void(ChatBskyConvo::GetMessagesOutput::SharedPtr)>;
using LeaveConvoSuccessCb = std::function<void(ChatBskyConvo::LeaveConvoOutput::SharedPtr)>;
using MessageSuccessCb = std::function<void(ChatBskyConvo::MessageView::SharedPtr)>;
using ReactionSuccessCb = std::function<void(ChatBskyConvo::MessageOutput::SharedPtr)>;
using UpdateAllReadSuccessCb = std::function<void(ChatBskyConvo::UpdateAllReadOutput::SharedPtr)>;

// chat.bsky.group
using AddMembersSuccessCb = std::function<void(ChatBskyGroup::AddMembersOutput::SharedPtr)>;
using JoinLinkPreviewsSuccessCb = std::function<void(ChatBskyGroup::JoinLinkPreviewsOutput::SharedPtr)>;
using JoinLinkSuccessCb = std::function<void(ChatBskyGroup::JoinLinkOutput::SharedPtr)>;
using JoinRequestsSuccessCb = std::function<void(ChatBskyGroup::JoinRequestsOutput::SharedPtr)>;
using RequestJoinSuccessCb = std::function<void(ChatBskyGroup::RequestJoinOutput::SharedPtr)>;

// chat.bsky.notification
using ChatNotificationPreferencesSuccessCb = std::function<void(ChatBskyNotification::GetPreferencesOutput::SharedPtr)>;

// com.atproto.identity
using ResolveHandleSuccessCb = std::function<void(ATProto::ComATProtoIdentity::ResolveHandleOutput::SharedPtr)>;

// com.atproto.repo
using ApplyWritesSuccesCb = std::function<void(ComATProtoRepo::ApplyWritesOutput::SharedPtr)>;
using CreateRecordSuccessCb = std::function<void(ComATProtoRepo::StrongRef::SharedPtr)>;
using GetRecordSuccessCb = std::function<void(ComATProtoRepo::Record::SharedPtr)>;
using ListRecordsSuccessCb = std::function<void(ComATProtoRepo::ListRecordsOutput::SharedPtr)>;
using PutRecordSuccessCb = std::function<void(ComATProtoRepo::StrongRef::SharedPtr)>;

// com.atproto.server
using GetAccountInviteCodesSuccessCb = std::function<void(ComATProtoServer::GetAccountInviteCodesOutput::SharedPtr)>;
using GetServiceAuthSuccessCb = std::function<void(ComATProtoServer::GetServiceAuthOutput::SharedPtr)>;
using RequestEmailUpdateSuccessCb = std::function<void(ComATProtoServer::RequestEmailUpdateOutput::SharedPtr)>;

// tools.onzone.inbox
using OzoneInboxActionedSubjectsCb = std::function<void(ToolsOzoneInbox::ListActionedSubjectsOutput::SharedPtr)>;
using OzoneInboxAccountStatusCb = std::function<void(ToolsOzoneInbox::GetAccountStatusOutput::SharedPtr)>;
using OzoneInboxGetActionedSubjectCb = std::function<void(ToolsOzoneInbox::SubjectViewDetail::SharedPtr)>;
using OzoneInboxGetReportCb = std::function<void(ToolsOzoneInbox::GetReportOutput::SharedPtr)>;
using OzoneInboxNotificationPreferencesCb = std::function<void(ToolsOzoneInbox::NotificationPreferences::SharedPtr)>;
using OzoneInboxReportsCb = std::function<void(ToolsOzoneInbox::ListReportsOutput::SharedPtr)>;
using OzoneInboxSubjectCb = std::function<void(ToolsOzoneInbox::SubjectView::SharedPtr)>;
using OzoneInboxUnreadCountCb = std::function<void(ToolsOzoneInbox::UnreadCounts::SharedPtr)>;

}