package com.google.perfetto.sdk;

import android.annotation.SuppressLint;
import android.os.Bundle;
import android.text.format.Formatter;
import android.util.Log;
import android.widget.TextView;
import android.app.Activity;

import java.io.File;

@SuppressLint("SetTextI18n")
public class MainActivity extends Activity {

    private static final String TAG = MainActivity.class.getSimpleName();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        File perfettoOutput = new File(getFilesDir(), "from_java_example.pftrace");
        String perfettoOutputPath = perfettoOutput.getAbsolutePath();
        Log.i(TAG, "perfettoOutputPath: " + perfettoOutputPath);

        TextView tv = (TextView) findViewById(R.id.sample_text);
        int perfetto_result = PerfettoExampleWrapper.doRunPerfettoMain(perfettoOutputPath);

        String outputFileSize = Formatter.formatShortFileSize(this, perfettoOutput.length());

        String message = "Perfetto result (expected result: 0): " + perfetto_result
                + ", output file size (expected size ~1.4kB): " + outputFileSize + ".";
        Log.i(TAG, message);
        tv.setText(message);
    }

}
