// Quillbinder for Android (Android 0.100.0, to-do items 119 and 140): the foreground service that keeps the app running
// while Speech Transcription records, with the screen off or another app in front. Android stops an app that is away
// unless a foreground service with a notification runs; a service that uses the microphone may only be started while
// the app is in front, which it is when the writer starts a recording. core/KeepAliveAndroid.cpp starts it with the first
// reason to keep running and stops it with the last (core/KeepAlive.h).
package io.github.shelin_boop.quillbinder;

import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

public class RecordService extends Service {
    private static final String CHANNEL = "quillbinder-recording";
    private static final int ID = 4711;
    private static final String ACTION_STOP = "io.github.shelin_boop.quillbinder.RecordService.STOP";
    private static boolean askedNotifications = false;

    /**
     * Starts (on) or stops the service; title and text are the notification's, in the program's language. microphone: a
     * reason records from the microphone (the service type "microphone"); else a file is transcribed ("dataSync").
     */
    public static void set(Context context, boolean on, boolean microphone, String title, String text) {
        Intent intent = new Intent(context, RecordService.class);
        if (!on) {
            // (audit ANDROIDPKG-1) the stop goes through the service, after the start's onStartCommand has called
            // startForeground(): a service started for the foreground and stopped before that call ends the app
            intent.setAction(ACTION_STOP);
            try {
                context.startService(intent);
            } catch (RuntimeException e) {
                Log.w("Quillbinder", "keepalive: the stop through the service failed, stopping it directly: " + e);
                context.stopService(new Intent(context, RecordService.class));
            }
            return;
        }
        askNotifications(context);
        intent.putExtra("title", title);
        intent.putExtra("text", text);
        intent.putExtra("microphone", microphone);
        try {
            if (Build.VERSION.SDK_INT >= 26)
                context.startForegroundService(intent);
            else
                context.startService(intent);
        } catch (RuntimeException e) {
            Log.w("Quillbinder", "keepalive: the recording service could not be started: " + e);
        }
    }

    // (audit ANDROIDPKG-2) Android 13 and later show the service's notification only with this permission, asked once per
    // start of the app, at the first recording or transcription (Android itself asks the writer)
    private static void askNotifications(Context context) {
        if (askedNotifications || Build.VERSION.SDK_INT < 33 || !(context instanceof Activity))
            return;
        askedNotifications = true;
        final String permission = "android.permission.POST_NOTIFICATIONS";
        if (context.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
            try {
                ((Activity) context).requestPermissions(new String[] { permission }, 4712);
            } catch (RuntimeException e) {
                Log.w("Quillbinder", "keepalive: the notification permission could not be asked for: " + e);
            }
        }
    }

    private void leaveForeground() {
        if (Build.VERSION.SDK_INT >= 24)
            stopForeground(STOP_FOREGROUND_REMOVE);
        else
            stopForeground(true);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && ACTION_STOP.equals(intent.getAction())) {
            // the last reason ended (the start's own onStartCommand ran before this one)
            leaveForeground();
            stopSelf();
            return START_NOT_STICKY;
        }
        String title = intent != null ? intent.getStringExtra("title") : null;
        String text = intent != null ? intent.getStringExtra("text") : null;
        boolean microphone = intent != null && intent.getBooleanExtra("microphone", false);
        if (title == null)
            title = "Quillbinder";
        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26) {
            NotificationManager nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
            if (nm != null && nm.getNotificationChannel(CHANNEL) == null)
                nm.createNotificationChannel(new NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW));
            b = new Notification.Builder(this, CHANNEL);
        } else {
            b = new Notification.Builder(this);
        }
        b.setContentTitle(title).setSmallIcon(getApplicationInfo().icon).setOngoing(true);
        if (text != null)
            b.setContentText(text);
        // a tap on the notification brings Quillbinder to the front
        Intent launch = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (launch != null)
            b.setContentIntent(PendingIntent.getActivity(this, 0, launch, PendingIntent.FLAG_IMMUTABLE));
        Notification n = b.build();
        // (audit ANDROIDPKG-1) startForeground() must be called once the service was started for the foreground, or Android
        // ends the app: the microphone's type for a recording, the data job's type for a file (no microphone permission
        // needed) and for a refused microphone type; the manifest's own types as the last way
        int[] types = Build.VERSION.SDK_INT >= 29
            ? (microphone ? new int[] { ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC }
                          : new int[] { ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC })
            : new int[0];
        boolean inForeground = false;
        for (int type : types) {
            try {
                startForeground(ID, n, type);
                inForeground = true;
                Log.i("Quillbinder", "keepalive: the recording service runs (type " + type + ")");
                break;
            } catch (RuntimeException e) {
                Log.w("Quillbinder", "keepalive: the service type " + type + " was refused: " + e);
            }
        }
        if (!inForeground) {
            try {
                startForeground(ID, n);
                inForeground = true;
                Log.i("Quillbinder", "keepalive: the recording service runs");
            } catch (RuntimeException e) {
                // Android refused every way: the job goes on as long as Android lets the app run
                Log.w("Quillbinder", "keepalive: the recording service was refused: " + e);
                stopSelf();
            }
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        leaveForeground();
        Log.i("Quillbinder", "keepalive: the recording service ended");
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
