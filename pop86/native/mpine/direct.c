// native/mpine/direct.c: read-only files are read straight from the card (win32.c ro_direct; aa1's menu load: 3.98 s -> 1.55 s of card time)
int game_direct_read(void) { return 1; }
