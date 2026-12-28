#ifndef THORCUTS_THORPNP_H
#define THORCUTS_THORPNP_H

#include "evdev.h"

#include <stdint.h>

/*
 * Running together with Thor PnP, the app that sorts controllers into players.
 *
 * Its daemon, hotseatd, wants the Thor's pad for itself and gives games a virtual one, just
 * as we do, so only one of us can own the pad. When it runs, it does, and we sit in front of
 * it: it lends us its open, grabbed descriptor of the pad and stops reading it, we match on
 * the events and send back the ones games should get. No twin, no takeover, no numbering of
 * ours; and if we die it simply reads the pad again.
 *
 * Two abstract sockets, both checked for a root peer because any app can take such a name:
 *
 *   "thorpnp.front"  hotseatd's, SOCK_SEQPACKET. To us: 'D' with a descriptor (SCM_RIGHTS)
 *                    for each new Thor pad, 'B' when it has put everything back and is about
 *                    to exit. From us: struct input_event[], at most TC_FRONT_MAX.
 *   "thorcuts.pad"   ours, held for as long as we may touch the pad or its numbering WITHOUT
 *                    hotseatd. It says nothing; hotseatd waits for it to vanish.
 *
 * Whoever starts takes its own name first and looks for the other's second, so two that start
 * together cannot miss each other. We are the one that yields.
 *
 * The other end is front.h in Thor PnP's repository.
 */
#define TC_FRONT_MAX 64

/* Connect to hotseatd. An fd, or -1 when it is not running. Cheap; polled once a second. */
int tc_front_connect(void);

/* Take "thorcuts.pad". An fd to keep open, or -1 if another helper of ours has it. */
int tc_front_claim(void);

typedef enum {
    TC_FRONT_NOTHING,   /* nothing to read now */
    TC_FRONT_PAD,       /* [pad_fd] is the pad. NEVER UNGRAB IT: the grab is hotseatd's too */
    TC_FRONT_BYE,       /* hotseatd stopped and the pad is back as Android had it */
    TC_FRONT_GONE,      /* hotseatd died; its cleanup script is still to come */
} tc_front_msg;

tc_front_msg tc_front_read(int fd, int *pad_fd);

/* Queue an event for the games; flush sends them, ended by a SYN_REPORT, as one packet.
   Both return 0, or -1 if hotseatd did not take them. */
int tc_front_emit(int fd, uint16_t type, uint16_t code, int32_t value);
int tc_front_flush(int fd);

#endif /* THORCUTS_THORPNP_H */
