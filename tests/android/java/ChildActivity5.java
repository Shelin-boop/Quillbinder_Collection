// The test apps' second process 5 (ChildActivity.java): the one that Android puts away as it does the program itself. Its manifest entry
// has no android.app.background_running (tests/android/TestPackage.cmake), so that Qt stops its timers, its sockets and its event loop.
package io.github.shelin_boop.quillbinder;

public class ChildActivity5 extends ChildActivity {
}
