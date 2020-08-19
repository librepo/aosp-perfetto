import {createEmptyRecordConfig, RecordConfig} from '../common/state';

interface ValidationResult {
  config: RecordConfig;
  errorMessage?: string;
}

export function validateConfig(
    config: {[key: string]: string|number|boolean|string[]|null}):
    ValidationResult {
  // Remove the keys that are not in both createEmptyRecordConfig and
  // config.
  const newConfig: RecordConfig = createEmptyRecordConfig();
  const ignoredKeys: string[] = [];
  // TODO(bsebastien): Also check that types of properties match.
  Object.entries(newConfig).forEach(([key, value]) => {
    if (key in config && typeof value === typeof config[key]) {
      newConfig[key] = config[key];
    } else {
      ignoredKeys.push(key);
    }
  });

  // Check if config has additional keys that are not in
  // createEmptyRecordConfig().
  for (const key of Object.keys(config)) {
    if (!(key in newConfig)) {
      ignoredKeys.push(key);
    }
  }

  if (ignoredKeys.length > 0) {
    // At least return an empty RecordConfig if nothing match.
    return {
      errorMessage: 'Warning: Loaded config contains incompatible keys.\n\
        It may have been created with an older version of the UI.\n\
        Ignored keys: ' +
          ignoredKeys.join(' '),
      config: newConfig,
    };
  }
  return {config: newConfig};
}