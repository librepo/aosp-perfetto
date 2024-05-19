import {raf} from '../core/raf_scheduler';

export enum OmniboxMode {
  Search,
  Query,
  Command,
  Prompt,
}

export interface PromptOption {
  key: string;
  displayName: string;
}

interface Prompt {
  text: string;
  options?: PromptOption[];
  resolve(result: string): void;
  reject(): void;
}

export class OmniboxManager {
  private _omniboxMode = OmniboxMode.Search;
  private _focusOmniboxNextRender = false;
  private _pendingCursorPlacement?: number;
  private _pendingPrompt?: Prompt;
  private _text = '';
  private _omniboxSelectionIndex = 0;

  get omniboxMode(): OmniboxMode {
    return this._omniboxMode;
  }

  get pendingPrompt(): Prompt | undefined {
    return this._pendingPrompt;
  }

  get text(): string {
    return this._text;
  }

  get omniboxSelectionIndex(): number {
    return this._omniboxSelectionIndex;
  }

  get focusOmniboxNextRender(): boolean {
    return this._focusOmniboxNextRender;
  }

  get pendingCursorPlacement(): number | undefined {
    return this._pendingCursorPlacement;
  }

  setText(value: string): void {
    this._text = value;
  }

  setOmniboxSelectionIndex(index: number): void {
    this._omniboxSelectionIndex = index;
  }

  focusOmnibox(cursorPlacement?: number): void {
    this._focusOmniboxNextRender = true;
    this._pendingCursorPlacement = cursorPlacement;
    raf.scheduleFullRedraw();
  }

  clearOmniboxFocusFlag(): void {
    this._focusOmniboxNextRender = false;
    this._pendingCursorPlacement = undefined;
  }

  enterCommandMode(): void {
    this._omniboxMode = OmniboxMode.Command;
    this.resetOmnibox();
    this.rejectPendingPrompt();
    this._focusOmniboxNextRender = true;

    raf.scheduleFullRedraw();
  }

  enterQueryMode(): void {
    this._omniboxMode = OmniboxMode.Query;
    this.resetOmnibox();
    this.rejectPendingPrompt();
    this._focusOmniboxNextRender = true;

    raf.scheduleFullRedraw();
  }

  enterSearchMode(focusOmnibox: boolean): void {
    this._omniboxMode = OmniboxMode.Search;
    this.resetOmnibox();
    this.rejectPendingPrompt();

    if (focusOmnibox) {
      this._focusOmniboxNextRender = true;
    }

    raf.scheduleFullRedraw();
  }

  // Start a prompt. If options are supplied, the user must pick one from the
  // list, otherwise the input is free-form text.
  prompt(text: string, options?: PromptOption[]): Promise<string> {
    this._omniboxMode = OmniboxMode.Prompt;
    this.resetOmnibox();
    this.rejectPendingPrompt();

    const promise = new Promise<string>((resolve, reject) => {
      this._pendingPrompt = {
        text,
        options,
        resolve,
        reject,
      };
    });

    this._focusOmniboxNextRender = true;
    raf.scheduleFullRedraw();

    return promise;
  }

  // Resolve the pending prompt with a value to return to the prompter.
  resolvePrompt(value: string): void {
    if (this._pendingPrompt) {
      this._pendingPrompt.resolve(value);
      this._pendingPrompt = undefined;
    }
    this.enterSearchMode(false);
  }

  // Reject the prompt outright. Doing this will force the owner of the prompt
  // promise to catch, so only do this when things go seriously wrong.
  // Use |resolvePrompt(null)| to indicate cancellation.
  rejectPrompt(): void {
    if (this._pendingPrompt) {
      this._pendingPrompt.reject();
      this._pendingPrompt = undefined;
    }
    this.enterSearchMode(false);
  }

  private rejectPendingPrompt() {
    if (this._pendingPrompt) {
      this._pendingPrompt.reject();
      this._pendingPrompt = undefined;
    }
  }

  private resetOmnibox() {
    this._text = '';
    this._omniboxSelectionIndex = 0;
  }
}
