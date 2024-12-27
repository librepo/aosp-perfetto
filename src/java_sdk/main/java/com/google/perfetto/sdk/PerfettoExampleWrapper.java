package com.google.perfetto.sdk;

public class PerfettoExampleWrapper {

    static {
        System.loadLibrary("perfetto_jni_wrapper_lib");
    }

    public static int doRunPerfettoMain(String outputFilePath) {
        return new PerfettoExampleWrapper().runPerfettoMain(outputFilePath);
    }

    private native int runPerfettoMain(String outputFilePath);
}
