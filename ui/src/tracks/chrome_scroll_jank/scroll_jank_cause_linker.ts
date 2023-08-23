// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import m from 'mithril';
import {EngineProxy} from '../../common/engine';
import {LONG, NUM, STR} from '../../common/query_result';
import {duration, Time, time} from '../../common/time';
import {JANKY_LATENCY_NAME} from './event_latency_track';
import {getRenderThreadCauseLink} from './renderer_process_cause';

const EVENT_LATENCY_NAME = 'EventLatency';
const UNKNOWN_NAME = 'Unknown';

export class ScrollJankCauseLinker {
  private engine: EngineProxy;
  private sliceName = '';
  private eventLatencySliceId = -1;
  private sqlTableName = '';
  private isJank = false;

  private causeOfJank = '';
  private subCauseOfJank = '';
  private ts?: time;
  private dur?: duration;

  private widget: m.Child = '';

  public static async createScrollJankCauseLinker(
      sliceName: string, eventLatencySliceId: number, sqlTableName: string,
      engine: EngineProxy): Promise<ScrollJankCauseLinker> {
    const linker = new ScrollJankCauseLinker(
        sliceName, eventLatencySliceId, sqlTableName, engine);
    await linker.loadData();
    return linker;
  }

  public constructor(
      sliceName: string, eventLatencySliceId: number, sqlTableName: string,
      engine: EngineProxy) {
    this.sliceName = sliceName;
    this.eventLatencySliceId = eventLatencySliceId;
    this.sqlTableName = sqlTableName;
    this.engine = engine;
  }

  async loadData() {
    await this.loadJankDetails();
    await this.findTrackForCause();
  }

  private async loadJankDetails() {
    if (this.sliceName == JANKY_LATENCY_NAME) {
      this.isJank = true;
      await this.loadCauseDetails(this.eventLatencySliceId);
    } else if (this.sliceName == EVENT_LATENCY_NAME) {
      this.isJank = false;
      return;
    } else {
      const queryResult = await this.engine.query(`
        SELECT 
          id,
          name
        FROM ${this.sqlTableName}
        WHERE id IN (
          SELECT
            id
          FROM ancestor_slice(${this.eventLatencySliceId})
          WHERE name = '${EVENT_LATENCY_NAME}'
          LIMIT 1
        );
      `);

      const it = queryResult.firstRow({
        id: NUM,
        name: STR,
      });

      if (it.name == JANKY_LATENCY_NAME) {
        this.isJank = true;
        await this.loadCauseDetails(it.id);
      } else if (it.name == EVENT_LATENCY_NAME) {
        this.isJank = false;
        return;
      }
    }
  }

  private async loadCauseDetails(topLevelLatencyId: number) {
    const causeQueryResult = await this.engine.query(`
      SELECT
        IFNULL(cause_of_jank, '${UNKNOWN_NAME}') AS causeOfJank,
        IFNULL(sub_cause_of_jank, '${UNKNOWN_NAME}') AS subCauseOfJank
      FROM chrome_janky_frame_presentation_intervals
      WHERE event_latency_id = ${topLevelLatencyId}
    `);

    const causeIt = causeQueryResult.firstRow({
      causeOfJank: STR,
      subCauseOfJank: STR,
    });

    this.causeOfJank = causeIt.causeOfJank;
    this.subCauseOfJank = causeIt.subCauseOfJank;

    if (this.hasCauseOfJank()) {
      const cause = this.subCauseOfJank == UNKNOWN_NAME ? this.causeOfJank :
                                                          this.subCauseOfJank;
      const timeQueryResult = await this.engine.query(`
        SELECT
          ts,
          dur
        FROM descendant_slice(${topLevelLatencyId})
        WHERE name = '${cause}'
      `);

      const timeIt = timeQueryResult.firstRow({
        ts: LONG,
        dur: LONG,
      });

      this.ts = Time.fromRaw(timeIt.ts);
      this.dur = timeIt.dur;
    }
  }

  private async findTrackForCause() {
    if (!this.hasCauseOfJank()) {
      return;
    }

    if (this.hasSubCauseOfJank()) {
      switch (this.subCauseOfJank) {
        case 'SubmitToReceiveCompositorFrame':
        case 'ReceivedCompositorFrameToStartDraw':
        case 'StartDrawToSwapStart':
        case 'SwapStartToSwapEnd':
          this.widget = await getRenderThreadCauseLink(
              this.engine,
              this.eventLatencySliceId,
              'CrRendererMain',
              this.ts,
              this.dur);
          break;

        case 'SwapStartToBufferAvailable':
        case 'BufferAvailableToBufferReady':
        case 'BufferReadyToLatch':
        case 'LatchToSwapEnd':
        case 'SwapEndToPresentationCompositorFrame':
        default:
          return;
      }
    } else {
      switch (this.causeOfJank) {
        // Renderer Compositor thread
        case 'EndActivateToSubmitCompositorFrame':
        case 'RendererMainFinishedToEndActivate':
        case 'RendererMainFinishedToSubmitCompositorFrame':
        case 'SendBeginMainFrameToCommit':
        case 'Commit':
        case 'EndCommitToActivation':
        case 'Activation':
          this.widget = await getRenderThreadCauseLink(
              this.engine,
              this.eventLatencySliceId,
              'Compositor',
              this.ts,
              this.dur);
          break;

        case 'SubmitCompositorFrameToPresentationCompositorFrame':
          this.widget = await getRenderThreadCauseLink(
              this.engine,
              this.eventLatencySliceId,
              'CrRendererMain',
              this.ts,
              this.dur);
          break;

        case 'GenerationToBrowserMain':
        case 'GenerationToRendererCompositor':
        case 'BrowserMainToRendererCompositor':
        case 'RendererCompositorQueueingDelay':
        case 'RendererCompositorToMain':
        case 'RendererCompositorProcessing':
        case 'RendererMainProcessing':
        case 'ArrivedInRendererCompositorToTermination':
        case 'RendererCompositorStartedToTermination':
        case 'RendererMainFinishedToTermination':
        case 'RendererCompositorFinishedToTermination':
        case 'RendererMainStartedToTermination':
        case 'RendererCompositorFinishedToBeginImplFrame':
        case 'RendererCompositorFinishedToCommit':
        case 'RendererCompositorFinishedToEndCommit':
        case 'RendererCompositorFinishedToActivation':
        case 'RendererCompositorFinishedToEndActivate':
        case 'RendererCompositorFinishedToSubmitCompositorFrame':
        case 'RendererMainFinishedToBeginImplFrame':
        case 'RendererMainFinishedToSendBeginMainFrame':
        case 'RendererMainFinishedToCommit':
        case 'RendererMainFinishedToEndCommit':
        case 'RendererMainFinishedToActivation':
        case 'BeginImplFrameToSendBeginMainFrame':
        case 'RendererCompositorFinishedToSendBeginMainFrame':
        default:
          return;
      }
    }
  }

  private getProcess() {}

  private hasCauseOfJank() {
    return this.causeOfJank != '' && this.causeOfJank != UNKNOWN_NAME;
  }

  private hasSubCauseOfJank() {
    return this.subCauseOfJank != '' && this.subCauseOfJank != UNKNOWN_NAME;
  }

  isJankyLatency(): boolean {
    return this.isJank;
  }

  getCauseWidget(): m.Child {
    if (this.hasCauseOfJank()) {
      return this.widget;
    }
    return '';
  }
}
