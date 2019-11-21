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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_CHROME_COMPOSITOR_SCHEDULER_STATE_HANDLER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_CHROME_COMPOSITOR_SCHEDULER_STATE_HANDLER_H_

#include <array>

#include "protos/perfetto/trace/track_event/chrome_compositor_scheduler_state.pbzero.h"
#include "src/trace_processor/args_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/trace_storage.h"

namespace perfetto {
namespace trace_processor {
// A struct that holds all the StringIds, and knows how to add a
// |ChromeCompositorSchedulerState| as various rows in the args tables.
class ChromeCompositorSchedulerStateHandler {
 public:
  ChromeCompositorSchedulerStateHandler(TraceProcessorContext* context);

  void AddCCSchedulerStateToArgsTracker(
      const protos::pbzero::ChromeCompositorSchedulerState::Decoder& state,
      PacketSequenceState* sequence_state,
      size_t sequence_state_generation,
      RowId row,
      ArgsTracker* args_tracker);

 private:
  TraceProcessorContext* context_;
  // Everything below represents a "key/flat_key" in the args table. These
  // fields are taken from
  // //protos/perfetto/trace/track_event/chrome_compositor_scheduler_state.proto
  //
  // Any future additions should be added to the proper wrapping proto based on
  // the comments below.

  // Begin ChromeCompositorScheduler
  //
  //   Begin ChromeCompositorStateMachine::major_state()
  const StringId state_machine_major_state_next_action;
  const StringId state_machine_major_state_begin_impl_frame_state;
  const StringId state_machine_major_state_begin_main_frame_state;
  const StringId state_machine_major_state_layer_tree_frame_sink_state;
  const StringId state_machine_major_state_forced_redraw_state;
  //   End ChromeCompositorStateMachine::major_state()

  //   Begin ChromeCompositorStateMachine::minor_state()
  const StringId state_machine_minor_state_commit_count;
  const StringId state_machine_minor_state_current_frame_number;
  const StringId state_machine_minor_state_last_frame_number_submit_performed;
  const StringId state_machine_minor_state_last_frame_number_draw_performed;
  const StringId
      state_machine_minor_state_last_frame_number_begin_main_frame_sent;
  const StringId state_machine_minor_state_did_draw;
  const StringId
      state_machine_minor_state_did_send_begin_main_frame_for_current_frame;
  const StringId
      state_machine_minor_state_did_notify_begin_main_frame_not_expected_until;
  const StringId
      state_machine_minor_state_did_notify_begin_main_frame_not_expected_soon;
  const StringId state_machine_minor_state_wants_begin_main_frame_not_expected;
  const StringId state_machine_minor_state_did_commit_during_frame;
  const StringId state_machine_minor_state_did_invalidate_layer_tree_frame_sink;
  const StringId state_machine_minor_state_did_perform_impl_side_invalidaion;
  const StringId state_machine_minor_state_did_prepare_tiles;
  const StringId state_machine_minor_state_consecutive_checkerboard_animations;
  const StringId state_machine_minor_state_pending_submit_frames;
  const StringId
      state_machine_minor_state_submit_frames_with_current_layer_tree_frame_sink;
  const StringId state_machine_minor_state_needs_redraw;
  const StringId state_machine_minor_state_needs_prepare_tiles;
  const StringId state_machine_minor_state_needs_begin_main_frame;
  const StringId state_machine_minor_state_needs_one_begin_impl_frame;
  const StringId state_machine_minor_state_visible;
  const StringId state_machine_minor_state_begin_frame_source_paused;
  const StringId state_machine_minor_state_can_draw;
  const StringId state_machine_minor_state_resourceless_draw;
  const StringId state_machine_minor_state_has_pending_tree;
  const StringId state_machine_minor_state_pending_tree_is_ready_for_activation;
  const StringId state_machine_minor_state_active_tree_needs_first_draw;
  const StringId state_machine_minor_state_active_tree_is_ready_to_draw;
  const StringId
      state_machine_minor_state_did_create_and_initialize_first_layer_tree_frame_sink;
  const StringId state_machine_minor_state_tree_priority;
  const StringId state_machine_minor_state_scroll_handler_state;
  const StringId
      state_machine_minor_state_critical_begin_main_frame_to_activate_is_fast;
  const StringId state_machine_minor_state_main_thread_missed_last_deadline;
  const StringId
      state_machine_minor_state_skip_next_begin_main_frame_to_reduce_latency;
  const StringId state_machine_minor_state_video_needs_begin_frames;
  const StringId state_machine_minor_state_defer_begin_main_frame;
  const StringId state_machine_minor_state_last_commit_had_no_updates;
  const StringId state_machine_minor_state_did_draw_in_last_frame;
  const StringId state_machine_minor_state_did_submit_in_last_frame;
  const StringId state_machine_minor_state_needs_impl_side_invalidation;
  const StringId state_machine_minor_state_current_pending_tree_is_impl_side;
  const StringId state_machine_minor_state_previous_pending_tree_was_impl_side;
  const StringId
      state_machine_minor_state_processing_animation_worklets_for_active_tree;
  const StringId
      state_machine_minor_state_processing_animation_worklets_for_pending_tree;
  const StringId
      state_machine_minor_state_processing_paint_worklets_for_pending_tree;
  //   End ChromeCompositorStateMachine::minor_state()

  const StringId observing_begin_frame_source;
  const StringId begin_impl_frame_deadline_task;
  const StringId pending_begin_frame_task;
  const StringId skipped_last_frame_missed_exceeded_deadline;
  const StringId skipped_last_frame_to_reduce_latency;
  const StringId inside_action;
  const StringId deadline_mode;
  const StringId deadline_us;
  const StringId deadline_scheduled_at_us;
  const StringId now_us;
  const StringId now_to_deadline_us;
  const StringId now_to_deadline_scheduled_at_us;

  //   Begin ChromeCompositorSchedulerState::begin_impl_frame_args()
  const StringId begin_impl_frame_args_updated_at_us;
  const StringId begin_impl_frame_args_finished_at_us;
  const StringId begin_impl_frame_args_state;

  //     Begin BeginImplFrameArgs::current_args()
  //       An array of StringIds which can be indexed by getting the field
  //       number - 1 of the field you want to access.
  //
  //       For example:
  //         begin_impl_frame_args_current_args_ids[
  //             protos::pbzero::BeginFrameArgs::kSourceIdFieldNumber - 1].
  //
  //       Note that since SourceLocation splits into 3 fields
  //       (file, func, line) the associated StringIds can be found at
  //       (kSourceLocationFieldNumber - 1, kSourceLocationFieldNumber,
  //        kSourceLocationFieldNumber + 1).
  std::array<const StringId, 13> begin_impl_frame_args_current_args_ids_;
  //     End BeginImplFrameArgs::current_args()
  //
  //     Begin BeginImplFrameArgs::last_args()
  //       See comments on |begin_impl_frame_args_current_args_ids_| for layout
  //       of this array.
  std::array<const StringId, 13> begin_impl_frame_args_last_args_ids_;
  //     End BeginImplFrameArgs::last_args()
  //   End ChromeCompositorSchedulerState::begin_impl_frame_args()
  //
  //   Begin ChromeCompositorSchedulerState::begin_frame_observer_state()
  const StringId begin_frame_observer_state_dropped_begin_frame_args;
  //       See comments on |begin_impl_frame_args_current_args_ids_| for layout
  //       of this array.
  std::array<const StringId, 13>
      begin_frame_observer_state_last_begin_frame_args_ids_;
  //   End ChromeCompositorSchedulerState::begin_frame_observer_state()
  //
  //   Begin ChromeCompositorSchedulerState::begin_frame_source_state()
  const StringId begin_frame_source_state_source_id;
  //   End ChromeCompositorSchedulerState::begin_frame_source_state()
  //
  //   Begin ChromeCompositorSchedulerState::compositor_timing_history()
  const StringId
      compositor_timing_history_begin_main_frame_queue_critical_estimate_us;
  const StringId
      compositor_timing_history_begin_main_frame_queue_not_critical_estimate_us;
  const StringId
      compositor_timing_history_begin_main_frame_start_to_ready_to_commit_estimate_us;
  const StringId
      compositor_timing_history_commit_to_ready_to_activate_estimate_us;
  const StringId compositor_timing_history_prepare_tiles_estimate_us;
  const StringId compositor_timing_history_activate_estimate_us;
  const StringId compositor_timing_history_draw_estimate_us;
  //   End ChromeCompositorSchedulerState::compositor_timing_history()
  // End ChromeCompositorScheduler
};
}  // namespace trace_processor
}  // namespace perfetto
#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_CHROME_COMPOSITOR_SCHEDULER_STATE_HANDLER_H_
