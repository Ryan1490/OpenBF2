/* [CHOSEN, not recovered] docs/retail-fixes.md, "The server browser believes no name or number that is too long": the answer of a server to a full query,
 * in several packets, read by the parser of the SDK. No sockets, no SDK startup, no game content. */
#include "../BF2/External/GameSpy/serverbrowsing/sb_internal.h"
#include "../BF2/External/GameSpy/serverbrowsing/sb_ascii.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failed;
static void check(int holds, const char *what)
{
    if (holds) return;
    ++failed;
    printf("FAILED: %s\n", what);
}

static char packet[2048];
static int size;

static void byte(int value) { packet[size++] = (char)value; }
static void text(const char *words) { const int length = (int)strlen(words) + 1; memcpy(packet + size, words, length); size += length; }

/* One player key with two values, in a packet that has the name of the server as well. */
static SBServer answer(const char *key)
{
    const SBServer server = SBAllocServer(NULL, 0x0100007f, 16567);
    size = 0;
    text("splitnum");
    byte(0x80);                                 /* the first and the last */
    byte(0);                                    /* what belongs to the server */
    text("hostname"); text("A server");
    byte(0);
    byte(1);                                    /* what belongs to the players */
    text(key); byte(0); text("Ann"); text("Bob"); byte(0);
    text("score_"); byte(0); text("7"); text("9"); byte(0);
    byte(0);
    SBServerParseQR2FullKeysSplit(server, packet, size);
    return server;
}

static const char *value(SBServer server, const char *key) { return SBServerGetStringValueA(server, key, "-"); }

int main(void)
{
    char key[1200], first[1300];
    int length;
    SBServer server = answer("player_");
    check(!strcmp(value(server, "hostname"), "A server"), "the name of a server");
    check(!strcmp(value(server, "player_0"), "Ann") && !strcmp(value(server, "player_1"), "Bob"), "the players");
    check(!strcmp(value(server, "score_1"), "9"), "their scores");

    for (length = 90; length < 1100; length += length < 140 ? 1 : 97)
    {
        memset(key, 'k', (size_t)length);
        key[length] = 0;
        sprintf(first, "%s0", key);
        server = answer(key);
        check(!strcmp(value(server, "hostname"), "A server"), "what came before a long key");
        check(!strcmp(value(server, first), length < 100 ? "Ann" : "-"), "a key as long as in an answer of one packet, and no longer");
    }
    if (failed) printf("%u FAILED\n", failed);
    else printf("server reply: all checks passed\n");
    return failed ? 1 : 0;
}
