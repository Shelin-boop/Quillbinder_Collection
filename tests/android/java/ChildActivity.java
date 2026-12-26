// The test apps' second processes (Android 0.106.0, items 340 to 344; test builds only, never in the program's APK): a test
// starts a program, or a run of itself, as a process of its own, as it does on Linux and Windows. An app cannot start a program
// file; Android starts an activity of the app in another process when the manifest gives it android:process. The test apps'
// manifest (tests/android/CMakeLists.txt adds it) declares four of them, ChildActivity1 to ChildActivity4 in the processes
// ":child1" to ":child4"; Qt starts the app's main() there with the argument "--qb-child <n>", which reads what to run from the
// slot's folder (tests/android/childrun.cpp). Written for this test only.
package io.github.shelin_boop.quillbinder;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.content.Intent;
import android.util.Log;

public class ChildActivity extends PenActivity {
    /** Starts slot n's activity in its own task (the test's own window stays; Android shows the newest). */
    public static boolean start(Context context, int slot) {
        try {
            Intent i = new Intent();
            i.setClassName(context.getPackageName(), "io.github.shelin_boop.quillbinder.ChildActivity" + slot);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK | Intent.FLAG_ACTIVITY_NEW_DOCUMENT);
            context.startActivity(i);
            return true;
        } catch (Exception e) {
            Log.w("Quillbinder", "the test's second process " + slot + " could not be started: " + e);
            return false;
        }
    }

    /** (0.111.0) Another activity of the app in front, by its task: one that is put away cannot do it itself. */
    public static boolean toFront(Activity activity, int task) {
        try {
            ActivityManager am = (ActivityManager) activity.getSystemService(Context.ACTIVITY_SERVICE);
            am.moveTaskToFront(task, 0);
            return true;
        } catch (Exception e) {
            Log.w("Quillbinder", "the test's task " + task + " could not come to the front: " + e);
            return false;
        }
    }

    /** This process's activity in front of the app's others (the test's driver asks for it before Android's keys go to it). */
    public static boolean toFront(Activity activity) {
        try {
            ActivityManager am = (ActivityManager) activity.getSystemService(Context.ACTIVITY_SERVICE);
            am.moveTaskToFront(activity.getTaskId(), 0);
            return true;
        } catch (Exception e) {
            Log.w("Quillbinder", "the test's second process could not come to the front: " + e);
            return false;
        }
    }
}
