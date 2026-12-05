#!/bin/sh
# uim-hotplug.sh — keep the SIM provisioned across runtime insert/remove.
#
# The modem reports card/tray changes as UIM slot-status indications; this
# daemon watches them and re-runs the provisioning (uim-provision.sh), then
# nudges ModemManager to re-probe.  Without it a hot-swapped SIM stays
# unprovisioned until the next boot.
QRTR_NODE=${QRTR_NODE:-0}
QRTR=qrtr://$QRTR_NODE
log() { echo "[uim-hotplug] $*" >&2; }

LAST=/run/uim-hotplug.last
while :; do
    # Streams until the modem restarts (or qmicli dies) — then we reconnect.
    qmicli -d "$QRTR" --uim-monitor-slot-status 2>/dev/null | while read -r line; do
        case "$line" in
            *"Received slot status indication"*)
                # The modem can emit the same indication every few seconds when
                # the tray is empty.  Only act when the actual state changes,
                # otherwise we would restart ModemManager in a loop.
                sig=$(timeout 5 qmicli -d "$QRTR" --uim-get-slot-status 2>/dev/null \
                    | grep -E "Physical slot|Card status" \
                    | sed 's/[[:space:]]\{1,\}/ /g' | tr '\n' ';')
                [ -n "$sig" ] || sig=unknown
                if [ "$sig" = "$(cat "$LAST" 2>/dev/null)" ]; then
                    continue
                fi
                echo "$sig" > "$LAST"
                log "slot state: $sig"
                sleep 3
                timeout 240 /usr/local/sbin/uim-provision.sh
                case "$sig" in
                    *"Card status: present"*)
                        systemctl --no-block try-restart ModemManager.service
                        ;;
                    *)
                        log "no card present; keeping ModemManager"
                        ;;
                esac
                ;;
        esac
    done
    sleep 5
done
