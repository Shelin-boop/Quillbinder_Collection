// Other apps of the tablet that the program starts (Android 0.106.0): Format > Bibliography/Citations... opens the citation
// manager the writer chose in File > Options > General > Citations, by the app's package name, as Linux and Windows start the
// program named there. Android lets an app see only the apps it declares (AndroidManifest.xml, <queries>: the apps of
// Android's app list).
package io.github.shelin_boop.quillbinder;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;

import java.util.List;
import java.util.Map;
import java.util.TreeMap;

public class Apps {
    // The apps a writer can start (those of Android's app list, this one left out): a line each, "<name>\t<package>", by name.
    public static String launchable(Context context) {
        final StringBuilder out = new StringBuilder();
        try {
            final PackageManager pm = context.getPackageManager();
            final Intent main = new Intent(Intent.ACTION_MAIN);
            main.addCategory(Intent.CATEGORY_LAUNCHER);
            final List<ResolveInfo> found = pm.queryIntentActivities(main, 0);
            final TreeMap<String, String> byName = new TreeMap<String, String>(String.CASE_INSENSITIVE_ORDER);
            for (ResolveInfo r : found) {
                if (r.activityInfo == null)
                    continue;
                final String pkg = r.activityInfo.packageName;
                if (pkg == null || pkg.equals(context.getPackageName()))
                    continue;
                final String label = String.valueOf(r.loadLabel(pm)).replace('\t', ' ').replace('\n', ' ');
                byName.put(label + "\u0000" + pkg, label + "\t" + pkg);
            }
            for (Map.Entry<String, String> e : byName.entrySet())
                out.append(e.getValue()).append('\n');
        } catch (Throwable t) {
            // no list: the writer types the package's name
        }
        return out.toString();
    }

    // Starts the app of this package (its first page, in a task of its own); false when the tablet has no such app.
    public static boolean start(Context context, String pkg) {
        try {
            final Intent i = context.getPackageManager().getLaunchIntentForPackage(pkg);
            if (i == null)
                return false;
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(i);
            return true;
        } catch (Throwable t) {
            return false;
        }
    }
}
