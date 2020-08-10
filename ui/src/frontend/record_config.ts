import {Actions} from '../common/actions';
import {createEmptyRecordConfig, RecordConfig} from '../common/state';
import {globals} from './globals';

const LOCAL_STORAGE_RECORD_CONFIGS_KEY = 'recordConfigs';

interface ValidationResult {
  config?: RecordConfig;
  errorMessage?: string;
}

class NamedRecordConfig {
  title: string;
  data: RecordConfig;
  key: string;

  constructor(title: string, data: RecordConfig, key: string) {
    this.title = title;
    this.data = data;
    this.key = key;
  }
}

class RecordConfigStore {
  configToUse: string;
  titleConfig: string;
  recordConfigs: NamedRecordConfig[];

  constructor() {
    this.configToUse = '';
    this.titleConfig = '';
    this.recordConfigs = [];
    this.init();
  }

  save(recordConfig: RecordConfig, title?: string): void {
    this.init();

    const config: NamedRecordConfig = new NamedRecordConfig(
        title ? title :
                (this.titleConfig.length === 0 ? new Date().toJSON() :
                                                 this.titleConfig),
        recordConfig,
        new Date().toJSON());

    this.recordConfigs.push(config);
    window.localStorage.setItem(
        LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify(this.recordConfigs));

    if (!title) this.titleConfig = '';
  }

  validateConfig(config: RecordConfig): ValidationResult {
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

    if (missingKeys.length > 0) {
      return {
        errorMessage: 'Warning: Loaded config contains incompatible keys.\n\
        It may have been created with an older version of the UI.\n\
        Ignored keys: ' +
            missingKeys.join(' ')
      };
    }
    return {config};
  }

  load(config: RecordConfig): RecordConfig|undefined {
    const validConfig: ValidationResult = this.validateConfig(config);

    if (validConfig.errorMessage) {
      console.warn(validConfig.errorMessage);
    }

    if (validConfig.config) {
      globals.dispatch(Actions.setRecordConfig({config: validConfig.config}));
      return validConfig.config;
    }
    return undefined;
  }

  delete(key: string): void {
    this.init();

    let idx = -1;
    for (let i = 0; i < this.recordConfigs.length; ++i) {
      if (this.recordConfigs[i].key === key) {
        idx = i;
        break;
      }
    }

    if (idx !== -1) {
      this.recordConfigs.splice(idx, 1);
      window.localStorage.setItem(
          LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify(this.recordConfigs));
    } else {
      // TODO(bsebastien): Show a warning message to the user in the UI.
      console.warn('The config selected doesn\'t exist any more');
    }
  }

  private emptyRecordConfigs(): void {
    this.recordConfigs = [];
    window.localStorage.setItem(
        LOCAL_STORAGE_RECORD_CONFIGS_KEY, JSON.stringify([]));
  }

  private init(): void {
    const configsLocalStorage =
        window.localStorage.getItem(LOCAL_STORAGE_RECORD_CONFIGS_KEY);

    if (configsLocalStorage) {
      try {
        const parsedConfigsLocalStorage: NamedRecordConfig[] =
            JSON.parse(configsLocalStorage);
        const validConfigLocalStorage: NamedRecordConfig[] = [];
        if (parsedConfigsLocalStorage.length > 0) {
          for (let i = 0; i < parsedConfigsLocalStorage.length; ++i) {
            if (parsedConfigsLocalStorage[i] instanceof NamedRecordConfig) {
              validConfigLocalStorage.push(parsedConfigsLocalStorage[i]);
            }
          }
          this.recordConfigs = validConfigLocalStorage;
          window.localStorage.setItem(
              LOCAL_STORAGE_RECORD_CONFIGS_KEY,
              JSON.stringify(validConfigLocalStorage));
        }
      } catch (e) {
        this.emptyRecordConfigs();
      }
    } else {
      this.emptyRecordConfigs();
    }
  }
}

// This class is a singleton to avoid many instances
// conflicting as they attempt to edit localStorage
export const recordConfigStore = new RecordConfigStore();