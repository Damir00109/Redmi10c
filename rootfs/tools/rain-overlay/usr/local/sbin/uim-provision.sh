#!/bin/sh
# uim-provision.sh — prepare the SIM for ModemManager.
#
# Both physical slots are supported for data (2026-12-01): binding the USIM
# app to a PRIMARY GW provisioning session on the slot that actually holds
# the card is enough; ModemManager then creates the bearer.  The old
# "slot 2 unsupported" result came from provisioning it as secondary and/or
# powering it off.  Keep both slots powered and bind primary GW to the USIM
# slot found below.
QRTR_NODE=${QRTR_NODE:-0}
QRTR=qrtr://$QRTR_NODE
log() { echo "[uim-provision] $*" >&2; }

card_status() { timeout 10 qmicli -d "$QRTR" --uim-get-card-status 2>/dev/null; }
slot_status() { timeout 10 qmicli -d "$QRTR" --uim-get-slot-status 2>/dev/null; }

# --- wait for UIM; power on both slots (the card may be in either) ---
for i in $(seq 1 60); do
    SLOTS=$(slot_status) && [ -n "$SLOTS" ] && break
    sleep 2
done
# The old version powered slot 2 off.  Power both slots so a card in either
# position is detected; an empty slot just NAKs, which is harmless.
timeout 10 qmicli -d "$QRTR" --uim-sim-power-on=1 >/dev/null 2>&1 || true
timeout 10 qmicli -d "$QRTR" --uim-sim-power-on=2 >/dev/null 2>&1 || true
sleep 2
SLOTS=$(slot_status)
# Nothing in either slot -> nothing to provision; exit before the unit's timeout.
if [ -n "$SLOTS" ] && ! echo "$SLOTS" | grep -q "Card status: present"; then
    log "no SIM inserted"
    exit 0
fi

# --- wait for the USIM app (modem powers the card well after UIM is up) ---
STATUS=""
for i in $(seq 1 90); do
    STATUS=$(card_status)
    echo "$STATUS" | grep -q "Application type:.*usim" && break
    sleep 2
done
echo "$STATUS" | grep -q "Application type:.*usim" || { log "no SIM app detected"; exit 0; }

# Find the first USIM app in ANY slot: track the current "Slot [N]" header,
# then take the AID printed on the line after "Application ID:".
PAIR=$(echo "$STATUS" | awk '
    /^Slot \[/ { slot=$2; gsub(/[^0-9]/, "", slot); usim=0 }
    /Application type:.*usim/ { usim=1 }
    /Application ID:/ && usim && !done {
        getline; while ($0 ~ /^[ \t]*$/) getline
        gsub(/[ \t]/, "")
        printf "%s %s", slot, $0; done=1
    }')
SLOT=${PAIR%% *}; AID=${PAIR##* }
[ -n "$SLOT" ] && [ -n "$AID" ] && [ "$SLOT" != "$AID" ] || { log "no SIM app detected"; exit 0; }

# Verify the current Primary GW session, not just its existence: if it points
# at another slot (e.g. SIM was moved between slots), "already provisioned"
# would leave data on the empty subscription -> cm error: no-service.
PRIMARY=$(echo "$STATUS" | awk '/Primary GW:/{print; exit}')
PRIM_SLOT=$(echo "$PRIMARY" | sed -n "s/.*slot '\\([0-9]*\\)'.*/\\1/p")
APP_STATE=$(echo "$STATUS" | awk '/Application state:/{print; exit}' \
    | sed -n "s/.*Application state: '\\([^']*\\)'.*/\\1/p")

if [ "$PRIM_SLOT" = "$SLOT" ] && [ "$APP_STATE" = "ready" ]; then
    log "already provisioned (slot $SLOT, app ready)"
    exit 0
fi

log "primary GW slot '${PRIM_SLOT:-none}' / app '${APP_STATE:-unknown}' != SIM slot $SLOT; re-binding"
if [ -n "$PRIM_SLOT" ] || [ "$APP_STATE" != "ready" ]; then
    # A session on another slot (or a stuck app) needs a power-cycle/reset
    # before change-provisioning, otherwise it fails with 'Internal'.
    timeout 10 qmicli -d "$QRTR" --uim-sim-power-off="$SLOT" >/dev/null 2>&1 \
        && log "SIM slot $SLOT powered off"
    sleep 2
    timeout 10 qmicli -d "$QRTR" --uim-sim-power-on="$SLOT" >/dev/null 2>&1 \
        && log "SIM slot $SLOT powered on"
    sleep 2
    timeout 10 qmicli -d "$QRTR" --uim-reset >/dev/null 2>&1 && log "UIM reset"
    sleep 2
fi

timeout 20 qmicli -d "$QRTR" --uim-change-provisioning-session \
    "session-type=primary-gw-provisioning,activate=yes,slot=$SLOT,aid=$AID" \
    && log "USIM bound (slot $SLOT)" || log "bind failed"
