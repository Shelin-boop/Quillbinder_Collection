kind: changed
areas: other
files: .github/workflows/android.yml, .github/workflows/android-system-test.yml
suites: packpins
state: finished

The Android build takes the AI engine 1.3 libraries (built from the sources Linux pins, with the processor threads the program sets and the tablet's graphics chip) from their ready-made pack instead of building them again in each run; the pin had named a pack from before 1.3, so every build made them anew. Nothing changes in the app.
