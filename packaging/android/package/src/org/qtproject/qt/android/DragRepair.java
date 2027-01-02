// Quillbinder for Android 0.116.0: dragging with a finger, a pen, or a mouse. Since Qt 6.12 a drag of the program is Android's own one
// (QtDragManager), and Qt 6.12.1 has three faults there (docs/dev-notes/android.md):
//  - Something that is dragged within the program alone (a line of a list that gets another place, a scene for the timeline) has no text
//    for other programs. Qt hands over no list of kinds at all then, and no drag began.
//  - A picture under the finger whose place nobody has said stands at -10, -10 for Qt. Android refuses that, and no drag began: the cards of
//    the corkboard, text dragged within a document.
//  - Another app that takes what was dragged says only "taken". Qt makes the program's usual way of it, which is "moved" nearly always, and
//    what was dragged would be taken out here. What another app takes is a copy: nothing goes away here for it.
// The class stands in Qt's own package because QtDragManager is open to that alone. Nothing of Qt is changed: this is the one manager that
// Qt then uses. When a later Qt has other names inside, nothing is put in place, and the log says so.
package org.qtproject.qt.android;

import android.graphics.Bitmap;
import android.util.Log;
import android.view.DragEvent;
import android.view.View;

import java.lang.reflect.Field;

public class DragRepair extends QtDragManager {
    private static final String TAG = "qb.tablet";
    private static Field pointer, source;

    private boolean droppedHere = false; // (Android's thread alone)

    /** Before Qt starts (its windows and its own side of a drag ask for the manager once). */
    public static void install() {
        try {
            final Field one = QtDragManager.class.getDeclaredField("m_instance");
            pointer = QtDragManager.class.getDeclaredField("m_nativePointer");
            source = QtDragManager.class.getDeclaredField("m_sourceView");
            for (Field f : new Field[] {one, pointer, source})
                f.setAccessible(true);
            synchronized (QtDragManager.class) {
                if (one.get(null) == null)
                    one.set(null, new DragRepair());
                else if (!(one.get(null) instanceof DragRepair))
                    Log.w(TAG, "dragging: Qt has its manager already, nothing is repaired");
            }
        } catch (ReflectiveOperationException | RuntimeException e) {
            Log.w(TAG, "dragging: nothing is repaired: " + e);
        }
    }

    @Override
    void startDrag(QtWindow window, String[] kinds, String[] texts, Bitmap picture, int x, int y) {
        if (kinds == null || texts == null)
            kinds = texts = new String[0];
        if (picture != null && window != null) {
            final boolean nowhere = x < 0 || y < 0;
            final double wide = picture.getWidth(), high = picture.getHeight(), room = (double) window.getWidth() * window.getHeight();
            // (for a text Qt takes a picture of the whole page, which would hide the place where the text is to go)
            if (room > 0 && wide * high > room / 4) {
                final double times = Math.sqrt(room / 16 / (wide * high));
                picture = Bitmap.createScaledBitmap(picture, Math.max(1, (int) (wide * times)), Math.max(1, (int) (high * times)), true);
                x = (int) (x * times);
                y = (int) (y * times);
            }
            if (nowhere) {
                x = picture.getWidth() / 2;
                y = picture.getHeight() / 2;
            }
        }
        super.startDrag(window, kinds, texts, picture, x, y);
    }

    @Override
    public boolean onDrag(View view, DragEvent event) {
        switch (event.getAction()) {
            case DragEvent.ACTION_DRAG_STARTED:
                droppedHere = false;
                break;
            case DragEvent.ACTION_DROP:
                droppedHere = true;
                break;
            case DragEvent.ACTION_DRAG_ENDED:
                if (event.getResult() && !droppedHere)
                    return takenElsewhere(view);
                break;
            default:
                break;
        }
        return super.onDrag(view, event);
    }

    /** What Qt does at the end of a drag, and "not taken" in place of "taken". */
    private boolean takenElsewhere(View view) {
        try {
            source.set(this, null);
            final long qt = pointer.getLong(this);
            final String[] none = new String[0];
            return qt != 0 && onDragEvent(qt, view.getId(), DragEvent.ACTION_DRAG_ENDED, 0f, 0f, none, none, false);
        } catch (IllegalAccessException e) { // (install() has asked for both)
            throw new IllegalStateException(e);
        }
    }
}
