# Quickstart: Record traces on Chrome desktop

Perfetto can capture traces right from the Chrome browser on desktop. It captures traces across all open tabs.

## Recording a trace

1. Navigate to [ui.perfetto.dev](https://ui.perfetto.dev/) and select **"Record new trace"** from the left menu.
    > If you are using Perfetto UI for the first time, you have to install [Perfetto UI](https://chrome.google.com/webstore/detail/perfetto-ui/lfmkphfpdbjijhpomgecfikhfohaoine) Chrome extension.
2. Set **"Target platform"** field as **"Chrome"**.
3. Сonfigure settings in **"Recording settings"**.

   So far "Long trace" mode is not available for Chrome desktop.

    > Tips:
    >
    > - To save current settings and apply them later go to "Saved configs" menu.
    > - To share your settings go to "Recording command" menu.
>
4. Select what probes you want to capture in **"Chrome"** menu.
5. Now you can star record traces. Press **"Start recording"** button.
6. Wait for the tracing to finish.

   **Do not close this tab!** Otherwise, tracing will stop and results will be lost.

7. Trace is ready. You can find and analyze it in the left menu **"Current Trace"**.

    > **IMPORTANT**: If you want to share a trace, keep in mind that it will contain the URL and Title of all open tabs, URLs of subresources used by each tab, extension IDs, hardware identifying details, and other similar information that you may not want to make public.
