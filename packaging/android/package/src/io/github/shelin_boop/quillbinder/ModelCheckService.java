// Quillbinder for Android (1.0): the test transcription of the add-on Transcription Model in a process of its own. A model
// file of the writer's own is loaded and run once, so a damaged file can end only this process, never the program (on Linux
// and Windows the add-on starts the program again for it; an app cannot). AndroidManifest.xml declares the service with
// android:process=":modelcheck" and the program's own library: Qt starts the program's main() there with the argument
// "--check-asr-model-service", which reads the add-on's request, writes the result and ends the process (core/AsrCheck.h).
package io.github.shelin_boop.quillbinder;

import android.content.Context;
import android.content.Intent;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtService;

public class ModelCheckService extends QtService {
    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        super.onStartCommand(intent, flags, startId);
        // a process that ended (the check done, or a damaged file that brought it down) is not started again by Android
        return START_NOT_STICKY;
    }

    /** Starts the service (the add-on wrote its request first); false: it could not be started. */
    public static boolean start(Context context) {
        try {
            return context.startService(new Intent(context, ModelCheckService.class)) != null;
        } catch (Exception e) {
            Log.w("Quillbinder", "the test transcription's service could not be started: " + e);
            return false;
        }
    }

    /** Stops the service (its process may already have ended). */
    public static void stop(Context context) {
        try {
            context.stopService(new Intent(context, ModelCheckService.class));
        } catch (Exception e) {
            Log.w("Quillbinder", "the test transcription's service could not be stopped: " + e);
        }
    }
}
