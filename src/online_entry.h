#ifndef MUGEN_ONLINE_ENTRY_H
#define MUGEN_ONLINE_ENTRY_H
/* Nonblocking JNI text entry. Keep the IDs in sync with Native.onlineEntry. */
enum { ENTRY_POLL, ENTRY_NAME, ENTRY_IP, ENTRY_PORT, ENTRY_CODE, ENTRY_LOAD };
int Mugen_OnlineEntry(int kind, const char *initial, char *out, int capacity);
#endif
