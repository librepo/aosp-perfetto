/**
 * The app startup metric JSON schema.
 */
export interface StartupMetric {
  android_startup: {
    startup?: Array<Startup>;
  };
}

export interface Startup {
  // The app startup id.
  startup_id: number;
  // The startup type one of (cold | warm | hot)
  startup_type: string;
  // The app package name.
  package_name: string;
  // The name of the process.
  process_name: string;
  // Important event timestamps.
  event_timestamps: {
    intent_received: number;
    first_frame: number;
  };
  // First frame
  to_first_frame: {
    dur_ns: number;
  };
  // The package optimization status.
  optimization_status?: Array<OptimizationStatus>;
}

/**
 * The optimization status of code loaded by an app package.
 */
export interface OptimizationStatus {
  // The location of the odex file; contains useful information about the app package.
  location: string;
  // The compilation filter
  // one of speed, speed-profile, verify and some other variants of unknown.
  compilation_filter: string;
  // Useful information about how we ended up with this compilation state.
  // cmdline, bgdexopt etc.
  compilation_reason: string;
  summary: string;
}
