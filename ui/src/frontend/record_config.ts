import {Actions} from '../common/actions';
import {createEmptyRecordConfig, RecordConfig} from '../common/state';
import {globals} from './globals';

const LOCAL_STORAGE_RECORD_CONFIGS_KEY = 'recordConfigs';

interface NamedRecordConfig {
  title: string;
  data: RecordConfig;
  key: string;
}

interface NamedRecordConfigs {
  configs: NamedRecordConfig[];
}

class RecordConfigStore {
  configToUse: string;
  titleConfig: string;
  initializeOnceRecordConfig: boolean;
  recordConfigs: NamedRecordConfigs;

  constructor() {
    this.configToUse = '';
    this.titleConfig = '';
    this.initializeOnceRecordConfig = false;
    this.recordConfigs = {configs: []};
  }

  save(): void {
    this.init(false);

    const config: NamedRecordConfig = {
      title: this.titleConfig.length === 0 ? new Date().toJSON() :
                                             this.titleConfig,
      data: globals.state.recordConfig,
      key: new Date().toJSON()
    };

    this.recordConfigs.configs.push(config);
    window.localStorage.setItem(
        LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify(this.recordConfigs));

    this.titleConfig = '';

    globals.rafScheduler.scheduleFullRedraw();
  }

  load(config: RecordConfig): void {
    // Remove the keys that are not in both globals.state.recordConfig and
    // config.
    const newConfig: RecordConfig = createEmptyRecordConfig();
    const missingKeys: string[] = [];
    // TODO(bsebastien): Also check that types of properties match.
    Object.entries(config).forEach(([key, value]) => {
      if (key in newConfig && typeof value === typeof newConfig[key]) {
        newConfig[key] = value;
      } else {
        missingKeys.push(key);
      }
    });

    // TODO(bsebastien): Show a warning message to the user in the UI.
    if (missingKeys.length > 0) {
      console.warn(
          'Warning: Loaded config contains incompatible keys.\n\
                It may have been created with an older version of the UI.\n\
                Ignored keys: ',
          missingKeys.join(' '));
    }

    globals.dispatch(Actions.setRecordConfig({config: newConfig}));
  }

  delete(key: string): void {
    this.init(false);

    let idx = -1;
    for (let i = 0; i < this.recordConfigs.configs.length; ++i) {
      if (this.recordConfigs.configs[i].key === key) {
        idx = i;
        break;
      }
    }

    if (idx !== -1) {
      this.recordConfigs.configs.splice(idx, 1);
      window.localStorage.setItem(
          LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify(this.recordConfigs));
    } else {
      // TODO(bsebastien): Show a warning message to the user in the UI.
      console.warn('The config selected doesn\'t exist any more');
    }

    globals.rafScheduler.scheduleFullRedraw();
  }

  emptyRecordConfigs(): void {
    const configs: NamedRecordConfigs = {configs: []};
    this.recordConfigs = configs;
    window.localStorage.setItem(
        LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify(configs));
  }

  init(initializeOnce: boolean): void {
    if (initializeOnce === true && this.initializeOnceRecordConfig === true) {
      return;
    }

    // Arrives here only when the page is loaded for the first time or for
    // actions like delete/add items

    const configsLocalStorage =
        window.localStorage.getItem(LOCAL_STORAGE_RECORD_CONFIGS_KEY);
    if (configsLocalStorage) {
      try {
        this.recordConfigs = JSON.parse(configsLocalStorage);
      } catch (e) {
        this.emptyRecordConfigs();
      }
    } else {
      this.emptyRecordConfigs();
    }

    this.initializeOnceRecordConfig = true;
  }
}

// is decleared here because:
// 1) we need only use instance globally
// 2) there is not really a place where to declare it once
export const recordConfigStore = new RecordConfigStore();