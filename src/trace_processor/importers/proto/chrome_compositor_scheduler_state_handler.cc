/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/trace_processor/importers/proto/chrome_compositor_scheduler_state_handler.h"

#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/source_location.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {
// Converts the CC StateMachine's action into an Interned StringId found in
// |context|.
StringId ChromeCompositorSchedulerActionToString(
    int32_t action_int,
    TraceProcessorContext* context) {
  using protos::pbzero::ChromeCompositorSchedulerAction;
  // TODO(nuskos): Should I move all of these into member functions and then
  // make ALL enums be private member variables? Or better to keep all the enums
  // contained inside helper functions?
  static const StringId kNone = context->storage->InternString("NONE");
  static const StringId kSendBeginMainFrame =
      context->storage->InternString("SEND_BEGIN_MAIN_FRAME");
  static const StringId kCommit = context->storage->InternString("COMMIT");
  static const StringId kActivateSyncTree =
      context->storage->InternString("ACTIVATE_SYNC_TREE");
  static const StringId kDrawIfPossible =
      context->storage->InternString("DRAW_IF_POSSIBLE");
  static const StringId kDrawForced =
      context->storage->InternString("DRAW_FORCED");
  static const StringId kDrawAbort =
      context->storage->InternString("DRAW_ABORT");
  static const StringId kBeginLayerTreeFrameSinkCreation =
      context->storage->InternString("BEGIN_LAYER_TREE_FRAME_SINK_CREATION");
  static const StringId kPrepareTiles =
      context->storage->InternString("PREPARE_TILES");
  static const StringId kInvalidateLayerTreeFrameSink =
      context->storage->InternString("INVALIDATE_LAYER_TREE_FRAME_SINK");
  static const StringId kPerformImplSideInvalidation =
      context->storage->InternString("PERFORM_IMPL_SIDE_INVALIDATION");
  static const StringId kNotifyBeginMainFrameNotExpectedUntil =
      context->storage->InternString(
          "NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_UNTIL");
  static const StringId kNotifyBeginMainFrameNotExpectedSoon =
      context->storage->InternString(
          "NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_SOON");
  static const StringId kUnknown = context->storage->InternString("unknown");
  switch (action_int) {
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_NONE:
      return kNone;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_SEND_BEGIN_MAIN_FRAME:
      return kSendBeginMainFrame;
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_COMMIT:
      return kCommit;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_ACTIVATE_SYNC_TREE:
      return kActivateSyncTree;
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_DRAW_IF_POSSIBLE:
      return kDrawIfPossible;
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_DRAW_FORCED:
      return kDrawForced;
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_DRAW_ABORT:
      return kDrawAbort;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_BEGIN_LAYER_TREE_FRAME_SINK_CREATION:
      return kBeginLayerTreeFrameSinkCreation;
    case ChromeCompositorSchedulerAction::CC_SCHEDULER_ACTION_PREPARE_TILES:
      return kPrepareTiles;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_INVALIDATE_LAYER_TREE_FRAME_SINK:
      return kInvalidateLayerTreeFrameSink;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_PERFORM_IMPL_SIDE_INVALIDATION:
      return kPerformImplSideInvalidation;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_UNTIL:
      return kNotifyBeginMainFrameNotExpectedUntil;
    case ChromeCompositorSchedulerAction::
        CC_SCHEDULER_ACTION_NOTIFY_BEGIN_MAIN_FRAME_NOT_EXPECTED_SOON:
      return kNotifyBeginMainFrameNotExpectedSoon;
  }
  return kUnknown;
}

// Outputs to the args table all values found in the provided |args| to the
// column names in |field_ids|. Not that field_ids should be in the same order
// as the proto field order, and that SourceLocation takes up 3 slots found at
// 10, 11, and 12.
bool HandleBeginFrameArgs(const protos::pbzero::BeginFrameArgs::Decoder& args,
                          const std::array<const StringId, 13>& field_ids,
                          PacketSequenceState* sequence_state,
                          size_t sequence_state_generation,
                          RowId row,
                          ArgsTracker* args_tracker,
                          TraceProcessorContext* context) {
  using protos::pbzero::BeginFrameArgs;
  // TODO(nuskos): Do the first 10 fields.

  // Example for filling in state from interned data.
  if (args.has_source_location_iid()) {
    auto* decoder = sequence_state->LookupInternedMessage<
        protos::pbzero::InternedData::kSourceLocationsFieldNumber,
        protos::pbzero::SourceLocation>(sequence_state_generation,
                                        args.source_location_iid());
    if (!decoder) {
      return false;
    }
    StringId file_name_id = 0;
    StringId function_name_id = 0;
    uint32_t line_number = 0;

    TraceStorage* storage = context->storage.get();
    file_name_id = storage->InternString(decoder->file_name());
    function_name_id = storage->InternString(decoder->function_name());
    line_number = decoder->line_number();

    args_tracker->AddArg(
        row, field_ids[BeginFrameArgs::kSourceLocationFieldNumber - 1],
        field_ids[BeginFrameArgs::kSourceLocationFieldNumber - 1],
        Variadic::String(file_name_id));
    args_tracker->AddArg(row,
                         field_ids[BeginFrameArgs::kSourceLocationFieldNumber],
                         field_ids[BeginFrameArgs::kSourceLocationFieldNumber],
                         Variadic::String(function_name_id));
    args_tracker->AddArg(
        row, field_ids[BeginFrameArgs::kSourceLocationFieldNumber + 1],
        field_ids[BeginFrameArgs::kSourceLocationFieldNumber + 1],
        Variadic::UnsignedInteger(line_number));
  }

  return true;
}
}  // namespace

void ChromeCompositorSchedulerStateHandler::AddCCSchedulerStateToArgsTracker(
    const protos::pbzero::ChromeCompositorSchedulerState::Decoder& state,
    PacketSequenceState* sequence_state,
    size_t sequence_state_generation,
    RowId row,
    ArgsTracker* args_tracker) {
  // Begin ChromeCompositorScheduler
  //
  //   Begin ChromeCompositorStateMachine::major_state()
  protos::pbzero::ChromeCompositorStateMachine::MajorState::Decoder major_state(
      state.state_machine().data, state.state_machine().size);
  args_tracker->AddArg(row, state_machine_major_state_next_action,
                       state_machine_major_state_next_action,
                       Variadic::String(ChromeCompositorSchedulerActionToString(
                           major_state.next_action(), context_)));
  // TODO(nuskos): fill in major state.
  //   End ChromeCompositorStateMachine::major_state()
  //   Begin ChromeCompositorStateMachine::minor_state()
  // TODO(nuskos): Fill in minor state.
  //   End ChromeCompositorStateMachine::minor_state()

  // TODO(nuskos): Fill in top level fields of SchedulerState

  //   Begin begin_impl_frame_args
  protos::pbzero::BeginImplFrameArgs::Decoder begin_impl_frame_args(
      state.begin_impl_frame_args().data, state.begin_impl_frame_args().size);

  //     Begin BeginImplFrameArgs::current_args()
  PERFETTO_DCHECK(HandleBeginFrameArgs(
      protos::pbzero::BeginFrameArgs::Decoder(
          begin_impl_frame_args.current_args().data,
          begin_impl_frame_args.current_args().size),
      begin_impl_frame_args_current_args_ids_, sequence_state,
      sequence_state_generation, row, args_tracker, context_));
  //     End BeginImplFrameArgs::current_args()
  //     // TODO(nuskos): Handle remaining fields in begin_impl_frame_args
  //   End begin_impl_frame_args
  //   TODO(nuskos): Fill in remaining submessages found in SchedulerState.
}

// Construct just stores the context for future use, and interns all the field
// names.
ChromeCompositorSchedulerStateHandler::ChromeCompositorSchedulerStateHandler(
    TraceProcessorContext* context)
    : context_(context),
      // Begin ChromeCompositorScheduler
      //
      //   Begin ChromeCompositorStateMachine::major_state()
      state_machine_major_state_next_action(context->storage->InternString(
          "state_machine.major_state.next_action")),
      state_machine_major_state_begin_impl_frame_state(
          context->storage->InternString(
              "state_machine.major_state.begin_impl_frame_state")),
      state_machine_major_state_begin_main_frame_state(
          context->storage->InternString(
              "state_machine.major_state.begin_main_frame_state")),
      state_machine_major_state_layer_tree_frame_sink_state(
          context->storage->InternString(
              "state_machine.major_state.layer_tree_frame_sink_state")),
      state_machine_major_state_forced_redraw_state(
          context->storage->InternString(
              "state_machine.major_state.forced_redraw_state")),
      //   End ChromeCompositorStateMachine::major_state()

      //   Begin ChromeCompositorStateMachine::minor_state()
      state_machine_minor_state_commit_count(context->storage->InternString(
          "state_machine.minor_state.commit_count")),
      state_machine_minor_state_current_frame_number(
          context->storage->InternString(
              "state_machine.minor_state.current_frame_number")),
      state_machine_minor_state_last_frame_number_submit_performed(
          context->storage->InternString(
              "state_machine.minor_state.last_frame_number_submit_performed")),
      state_machine_minor_state_last_frame_number_draw_performed(
          context->storage->InternString(
              "state_machine.minor_state.last_frame_number_draw_performed")),
      state_machine_minor_state_last_frame_number_begin_main_frame_sent(
          context->storage->InternString("state_machine.minor_state.last_frame_"
                                         "number_begin_main_frame_sent")),
      state_machine_minor_state_did_draw(
          context->storage->InternString("state_machine.minor_state.did_draw")),
      state_machine_minor_state_did_send_begin_main_frame_for_current_frame(
          context->storage->InternString("state_machine.minor_state.did_send_"
                                         "begin_main_frame_for_current_frame")),
      state_machine_minor_state_did_notify_begin_main_frame_not_expected_until(
          context->storage->InternString(
              "state_machine.minor_state.did_notify_begin_main_frame_not_"
              "expected_until")),
      state_machine_minor_state_did_notify_begin_main_frame_not_expected_soon(
          context->storage->InternString("state_machine.minor_state.did_notify_"
                                         "begin_main_frame_not_expected_soon")),
      state_machine_minor_state_wants_begin_main_frame_not_expected(
          context->storage->InternString(
              "state_machine.minor_state.wants_begin_main_frame_not_expected")),
      state_machine_minor_state_did_commit_during_frame(
          context->storage->InternString(
              "state_machine.minor_state.did_commit_during_frame")),
      state_machine_minor_state_did_invalidate_layer_tree_frame_sink(
          context->storage->InternString("state_machine.minor_state.did_"
                                         "invalidate_layer_tree_frame_sink")),
      state_machine_minor_state_did_perform_impl_side_invalidaion(
          context->storage->InternString(
              "state_machine.minor_state.did_perform_impl_side_invalidaion")),
      state_machine_minor_state_did_prepare_tiles(
          context->storage->InternString(
              "state_machine.minor_state.did_prepare_tiles")),
      state_machine_minor_state_consecutive_checkerboard_animations(
          context->storage->InternString(
              "state_machine.minor_state.consecutive_checkerboard_animations")),
      state_machine_minor_state_pending_submit_frames(
          context->storage->InternString(
              "state_machine.minor_state.pending_submit_frames")),
      state_machine_minor_state_submit_frames_with_current_layer_tree_frame_sink(
          context->storage->InternString(
              "state_machine.minor_state.submit_frames_with_current_layer_tree_"
              "frame_sink")),
      state_machine_minor_state_needs_redraw(context->storage->InternString(
          "state_machine.minor_state.needs_redraw")),
      state_machine_minor_state_needs_prepare_tiles(
          context->storage->InternString(
              "state_machine.minor_state.needs_prepare_tiles")),
      state_machine_minor_state_needs_begin_main_frame(
          context->storage->InternString(
              "state_machine.minor_state.needs_begin_main_frame")),
      state_machine_minor_state_needs_one_begin_impl_frame(
          context->storage->InternString(
              "state_machine.minor_state.needs_one_begin_impl_frame")),
      state_machine_minor_state_visible(
          context->storage->InternString("state_machine.minor_state.visible")),
      state_machine_minor_state_begin_frame_source_paused(
          context->storage->InternString(
              "state_machine.minor_state.begin_frame_source_paused")),
      state_machine_minor_state_can_draw(
          context->storage->InternString("state_machine.minor_state.can_draw")),
      state_machine_minor_state_resourceless_draw(
          context->storage->InternString(
              "state_machine.minor_state.resourceless_draw")),
      state_machine_minor_state_has_pending_tree(context->storage->InternString(
          "state_machine.minor_state.has_pending_tree")),
      state_machine_minor_state_pending_tree_is_ready_for_activation(
          context->storage->InternString("state_machine.minor_state.pending_"
                                         "tree_is_ready_for_activation")),
      state_machine_minor_state_active_tree_needs_first_draw(
          context->storage->InternString(
              "state_machine.minor_state.active_tree_needs_first_draw")),
      state_machine_minor_state_active_tree_is_ready_to_draw(
          context->storage->InternString(
              "state_machine.minor_state.active_tree_is_ready_to_draw")),
      state_machine_minor_state_did_create_and_initialize_first_layer_tree_frame_sink(
          context->storage->InternString(
              "state_machine.minor_state.did_create_and_initialize_first_layer_"
              "tree_frame_sink")),
      state_machine_minor_state_tree_priority(context->storage->InternString(
          "state_machine.minor_state.tree_priority")),
      state_machine_minor_state_scroll_handler_state(
          context->storage->InternString(
              "state_machine.minor_state.scroll_handler_state")),
      state_machine_minor_state_critical_begin_main_frame_to_activate_is_fast(
          context->storage->InternString(
              "state_machine.minor_state.critical_begin_main_frame_to_activate_"
              "is_fast")),
      state_machine_minor_state_main_thread_missed_last_deadline(
          context->storage->InternString(
              "state_machine.minor_state.main_thread_missed_last_deadline")),
      state_machine_minor_state_skip_next_begin_main_frame_to_reduce_latency(
          context->storage->InternString("state_machine.minor_state.skip_next_"
                                         "begin_main_frame_to_reduce_latency")),
      state_machine_minor_state_video_needs_begin_frames(
          context->storage->InternString(
              "state_machine.minor_state.video_needs_begin_frames")),
      state_machine_minor_state_defer_begin_main_frame(
          context->storage->InternString(
              "state_machine.minor_state.defer_begin_main_frame")),
      state_machine_minor_state_last_commit_had_no_updates(
          context->storage->InternString(
              "state_machine.minor_state.last_commit_had_no_updates")),
      state_machine_minor_state_did_draw_in_last_frame(
          context->storage->InternString(
              "state_machine.minor_state.did_draw_in_last_frame")),
      state_machine_minor_state_did_submit_in_last_frame(
          context->storage->InternString(
              "state_machine.minor_state.did_submit_in_last_frame")),
      state_machine_minor_state_needs_impl_side_invalidation(
          context->storage->InternString(
              "state_machine.minor_state.needs_impl_side_invalidation")),
      state_machine_minor_state_current_pending_tree_is_impl_side(
          context->storage->InternString(
              "state_machine.minor_state.current_pending_tree_is_impl_side")),
      state_machine_minor_state_previous_pending_tree_was_impl_side(
          context->storage->InternString(
              "state_machine.minor_state.previous_pending_tree_was_impl_side")),
      state_machine_minor_state_processing_animation_worklets_for_active_tree(
          context->storage->InternString("state_machine.minor_state.processing_"
                                         "animation_worklets_for_active_tree")),
      state_machine_minor_state_processing_animation_worklets_for_pending_tree(
          context->storage->InternString(
              "state_machine.minor_state.processing_animation_worklets_for_"
              "pending_tree")),
      state_machine_minor_state_processing_paint_worklets_for_pending_tree(
          context->storage->InternString("state_machine.minor_state.processing_"
                                         "paint_worklets_for_pending_tree")),
      //   End ChromeCompositorStateMachine::minor_state()

      observing_begin_frame_source(
          context->storage->InternString("observing_begin_frame_source")),
      begin_impl_frame_deadline_task(
          context->storage->InternString("begin_impl_frame_deadline_task")),
      pending_begin_frame_task(
          context->storage->InternString("pending_begin_frame_task")),
      skipped_last_frame_missed_exceeded_deadline(
          context->storage->InternString(
              "skipped_last_frame_missed_exceeded_deadline")),
      skipped_last_frame_to_reduce_latency(context->storage->InternString(
          "skipped_last_frame_to_reduce_latency")),
      inside_action(context->storage->InternString("inside_action")),
      deadline_mode(context->storage->InternString("deadline_mode")),
      deadline_us(context->storage->InternString("deadline_us")),
      deadline_scheduled_at_us(
          context->storage->InternString("deadline_scheduled_at_us")),
      now_us(context->storage->InternString("now_us")),
      now_to_deadline_us(context->storage->InternString("now_to_deadline_us")),
      now_to_deadline_scheduled_at_us(
          context->storage->InternString("now_to_deadline_scheduled_at_us")),

      //   Begin ChromeCompositorSchedulerState::begin_impl_frame_args()
      begin_impl_frame_args_updated_at_us(context->storage->InternString(
          "begin_impl_frame_args.updated_at_us")),
      begin_impl_frame_args_finished_at_us(context->storage->InternString(
          "begin_impl_frame_args.finished_at_us")),
      begin_impl_frame_args_state(
          context->storage->InternString("begin_impl_frame_args.state")),

      //     Begin BeginImplFrameArgs::current_args()
      begin_impl_frame_args_current_args_ids_{
          context->storage->InternString(
              "begin_impl_frame_args.current_args.type"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.source_id"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.sequence_number"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.frame_time_us"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.deadline_us"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.interval_us"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.on_critical_path"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.animate_only"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.program_counter"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.source_location_iid"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.source_location_file"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.source_location_func"),
          context->storage->InternString(
              "begin_impl_frame_args.current_args.source_location_line")},
      //     End BeginImplFrameArgs::current_args()
      //
      //     Begin BeginImplFrameArgs::last_args()
      begin_impl_frame_args_last_args_ids_{
          context->storage->InternString(
              "begin_impl_frame_args.last_args.type"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.source_id"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.sequence_number"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.frame_time_us"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.deadline_us"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.interval_us"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.on_critical_path"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.animate_only"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.program_counter"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.source_location_iid"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.source_location_file"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.source_location_func"),
          context->storage->InternString(
              "begin_impl_frame_args.last_args.source_location_line")},
      //     End BeginImplFrameArgs::last_args()
      //   End ChromeCompositorSchedulerState::begin_impl_frame_args()
      //
      //   Begin ChromeCompositorSchedulerState::begin_frame_observer_state()
      begin_frame_observer_state_dropped_begin_frame_args(
          context->storage->InternString(
              "begin_frame_observer_state.dropped_begin_frame_args")),
      begin_frame_observer_state_last_begin_frame_args_ids_{
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.type"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.source_id"),
          context->storage->InternString("begin_frame_observer_state.last_"
                                         "begin_frame_args_sequence_number"),
          context->storage->InternString("begin_frame_observer_state.last_"
                                         "begin_frame_args_frame_time_us"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.deadline_us"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.interval_us"),
          context->storage->InternString("begin_frame_observer_state.last_"
                                         "begin_frame_args_on_critical_path"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.animate_only"),
          context->storage->InternString("begin_frame_observer_state.last_"
                                         "begin_frame_args_program_counter"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.source_"
              "location_iid"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.source_"
              "location_file"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.source_"
              "location_func"),
          context->storage->InternString(
              "begin_frame_observer_state.last_begin_frame_args.source_"
              "location_line")},
      //   End ChromeCompositorSchedulerState::begin_frame_observer_state()
      //
      //   Begin ChromeCompositorSchedulerState::begin_frame_source_state()
      begin_frame_source_state_source_id(
          context->storage->InternString("begin_frame_source_state.source_id")),
      //   End ChromeCompositorSchedulerState::begin_frame_source_state()
      //
      //   Begin ChromeCompositorSchedulerState::compositor_timing_history()
      compositor_timing_history_begin_main_frame_queue_critical_estimate_us(
          context->storage->InternString("compositor_timing_history.begin_main_"
                                         "frame_queue_critical_estimate_us")),
      compositor_timing_history_begin_main_frame_queue_not_critical_estimate_us(
          context->storage->InternString(
              "compositor_timing_history.begin_main_frame_queue_not_critical_"
              "estimate_us")),
      compositor_timing_history_begin_main_frame_start_to_ready_to_commit_estimate_us(
          context->storage->InternString(
              "compositor_timing_history.begin_main_frame_start_to_ready_to_"
              "commit_estimate_us")),
      compositor_timing_history_commit_to_ready_to_activate_estimate_us(
          context->storage->InternString("compositor_timing_history.commit_to_"
                                         "ready_to_activate_estimate_us")),
      compositor_timing_history_prepare_tiles_estimate_us(
          context->storage->InternString(
              "compositor_timing_history.prepare_tiles_estimate_us")),
      compositor_timing_history_activate_estimate_us(
          context->storage->InternString(
              "compositor_timing_history.activate_estimate_us")),
      compositor_timing_history_draw_estimate_us(context->storage->InternString(
          "compositor_timing_history.draw_estimate_us"))
//   End ChromeCompositorSchedulerState::compositor_timing_history()
// End ChromeCompositorScheduler
{}
}  // namespace trace_processor
}  // namespace perfetto
