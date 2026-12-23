// Small services: parental control, add-on content, and other mostly-stubbed interfaces.
#include <string.h>

#include "../game.h"
#include "../hle.h"
#include "../ipc.h"
#include "../platform.h"

static void ok_logger(Service *s, IpcReq *req, IpcResp *resp) {
    LOG("[svc] %s cmd %u (ok)\n", s->name, req->cmd);
    resp_size(resp, 0x10);
}

static uint32_t new_event_handle(void) {
    uint32_t w, r;
    kernel_create_event_pair(&w, &r);
    return r;
}

// ------------------------------------------------------------------ pctl
static void pctl_service(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    switch (req->cmd) {
    case 1: break;  // Initialize
    case 1031: case 1035: case 1018: OUT(uint8_t, 0) = 0; resp_size(resp, 1); break;  // restrictions off
    case 1032: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;
    default: LOG("[pctl] IParentalControlService cmd %u (ok)\n", req->cmd);
    }
}

static void pctl_root(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    if (req->cmd == 0 || req->cmd == 1)
        ipc_return_object(resp, service_new("IParentalControlService", pctl_service, NULL));
}
SERVICE("pctl", pctl) { pctl_root(s, req, resp); }
SERVICE("pctl:s", pctl_s) { pctl_root(s, req, resp); }
SERVICE("pctl:a", pctl_a) { pctl_root(s, req, resp); }
SERVICE("pctl:r", pctl_r) { pctl_root(s, req, resp); }

// ------------------------------------------------------------------ aoc:u
// The game has no add-on content.
SERVICE("aoc:u", aoc_u) {
    (void)s;
    switch (req->cmd) {
    case 0: case 2: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;  // CountAddOnContent
    case 1: case 3: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;  // ListAddOnContent
    case 4: case 5: OUT(uint64_t, 0) = GAME_PROGRAM_ID + 0x1000; resp_size(resp, 8); break;  // GetAddOnContentBaseId
    case 6: case 7: LOG("[aoc] PrepareAddOnContent %u\n", IN(uint32_t, 0)); break;
    case 8: case 10: resp->copy_handles[resp->ncopy++] = new_event_handle(); break;  // ...ListChangedEvent
    default: ok_logger(s, req, resp);
    }
}

// ------------------------------------------------------------------ nfp:user (amiibo: no NFC reader)
// IUserManager hands out an IUser; the IUser reports no devices, so games see amiibo as unavailable instead of
// crashing on a missing object.
static void nfp_user(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    switch (req->cmd) {
    case 0: case 1: break;                                                // Initialize / Finalize
    case 2: OUT(int32_t, 0) = 0; resp_size(resp, 4); break;               // ListDevices: none
    case 17: case 18: case 23:                                            // Attach{Activate,Deactivate,Availability}Event
        resp->copy_handles[resp->ncopy++] = new_event_handle();
        break;
    case 19: OUT(uint32_t, 0) = 1; resp_size(resp, 4); break;            // GetState: initialized
    case 20: OUT(uint32_t, 0) = 0; resp_size(resp, 4); break;            // GetDeviceState: none
    default: LOG("[nfp] IUser cmd %u (ok)\n", req->cmd); resp_size(resp, 0x10);
    }
}

SERVICE("nfp:user", nfp_user_manager) {
    (void)s;
    if (req->cmd == 0) ipc_return_object(resp, service_new("IUser(nfp)", nfp_user, NULL));  // CreateUserInterface
    else LOG("[nfp] IUserManager cmd %u (ok)\n", req->cmd);
}

// ------------------------------------------------------------------ csrng
SERVICE("csrng", csrng) {
    (void)s;
    switch (req->cmd) {
    case 0: {  // GetRandomBytes
        IpcBuf *b = out_buf(req, 0);
        if (b) {
            uint32_t *p = (uint32_t *)(uintptr_t)b->addr;
            size_t words = b->size / 4;
            for (size_t i = 0; i < words; i++) p[i] = arc4random();
            size_t rem = b->size % 4;
            if (rem) {
                uint32_t v = arc4random();
                memcpy((uint8_t *)p + words * 4, &v, rem);
            }
        }
        resp_size(resp, 0);
        break;
    }
    default:
        LOG("[csrng] cmd %u\n", req->cmd);
        resp_size(resp, 0);
        break;
    }
}

// ------------------------------------------------------------------ friend
static void friend_service(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    switch (req->cmd) {
    case 0:  // GetCompletionEvent
        resp->copy_handles[resp->ncopy++] = new_event_handle();
        break;
    case 1:  // Cancel
        break;
    case 20701:  // GetPlayHistoryStatistics
        memset(resp->data, 0, 16);
        resp_size(resp, 16);
        break;
    default:
        LOG("[friend] IFriendService cmd %u (ok)\n", req->cmd);
        memset(resp->data, 0, 0x40);
        resp_size(resp, 0x40);
        break;
    }
}

static void friend_creator(Service *s, IpcReq *req, IpcResp *resp) {
    (void)s;
    switch (req->cmd) {
    case 0:  // CreateFriendService
        ipc_return_object(resp, service_new("IFriendService", friend_service, NULL));
        break;
    case 1:  // CreateNotificationService
        ipc_return_object(resp, service_new("INotificationService", friend_service, NULL));
        break;
    case 2:  // CreateDaemonSuspendSessionService
        ipc_return_object(resp, service_new("IDaemonSuspendSessionService", friend_service, NULL));
        break;
    default:
        LOG("[friend] IServiceCreator cmd %u (ok)\n", req->cmd);
        resp_size(resp, 0x10);
        break;
    }
}

SERVICE("friend:u", friend_u) { friend_creator(s, req, resp); }
SERVICE("friend:v", friend_v) { friend_creator(s, req, resp); }
SERVICE("friend:m", friend_m) { friend_creator(s, req, resp); }
SERVICE("friend:s", friend_s) { friend_creator(s, req, resp); }
SERVICE("friend:a", friend_a) { friend_creator(s, req, resp); }

