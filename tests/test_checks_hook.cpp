// Keep the test hook strong across link orders and toolchains.
extern void reportChecksForTest();
void preMatchChecks() { reportChecksForTest(); }
