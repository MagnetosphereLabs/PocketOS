extern uint32_t pocket_request(uint16_t handle);
extern int pocket_authorized(uint16_t handle, uint32_t request);
static struct ble_sm_pair_cmd pocket_waiting;
static uint16_t pocket_handle;
static uint32_t pocket_ticket;
static struct ble_npl_event pocket_event;

static void pocket_accept(struct ble_npl_event *event)
{
    (void)event;
    struct ble_sm_result res = {0};
    uint16_t id = pocket_handle;
    if (!pocket_authorized(id, pocket_ticket)) return;
    pocket_ticket = 0;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(&pocket_waiting, sizeof pocket_waiting);
    if (!om) {
        ble_gap_terminate(id, BLE_ERR_REM_USER_CONN_TERM);
        return;
    }
    ble_sm_pair_req_rx(id, &om, &res);
    ble_sm_process_result(id, &res);
    if (om) os_mbuf_free_chain(om);
    if (res.app_status) ble_gap_terminate(id, BLE_ERR_REM_USER_CONN_TERM);
}

void pocket_prepare_pairing(void)
{
    pocket_ticket = 0;
    ble_npl_event_init(&pocket_event, pocket_accept, NULL);
}

void pocket_continue_pairing(void)
{
    ble_npl_eventq_put(ble_hs_evq_get(), &pocket_event);
}

static int pocket_hold_request(uint16_t conn_handle, struct os_mbuf **om)
{
    struct ble_sm_pair_cmd req;
    uint32_t ticket;
    if (OS_MBUF_PKTLEN(*om) != sizeof req ||
        os_mbuf_copydata(*om, 0, sizeof req, &req) ||
        !(req.authreq & BLE_SM_PAIR_AUTHREQ_SC) ||
        req.max_enc_key_size != BLE_SM_PAIR_KEY_SZ_MAX ||
        !(ticket = pocket_request(conn_handle))) {

        ble_hs_lock();
        ble_sm_pair_fail_tx(conn_handle, BLE_SM_ERR_AUTHREQ);
        ble_hs_unlock();
        ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        return BLE_HS_EINVAL;
    }
    pocket_handle = conn_handle;
    pocket_waiting = req;
    pocket_ticket = ticket;
    return 0;
}
