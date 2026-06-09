#!/usr/bin/env python3
"""
CAN Time Sync to NTP Server

Receives AUTOSAR CAN time synchronization messages (SYNC/FUP) via PCAN
and serves as an NTP server for local time distribution.

Supports two CAN message formats:
  - ADAS_SYNCTime_500ms (CAN ID 0x5A4 / 1444)
  - CCU_SYNCTime_500ms  (CAN ID 0x594 / 1428)

Usage:
  python can_ntp_server.py --source adas
  python can_ntp_server.py --source ccu --ntp-port 10123
  python can_ntp_server.py --source adas --channel PCAN_USBBUS2 --bitrate 250000

Requirements:
  pip install python-can

Chrony configuration example:
    server 127.0.0.1 port 10123 minpoll 0 maxpoll 0
"""

import argparse
import logging
import socket
import struct
import threading
import time
from dataclasses import dataclass
from typing import Optional

import can

log = logging.getLogger("can_ntp")

SYNC_TYPE = 0x20
FUP_TYPE = 0x28

ADAS_CAN_ID = 0x5A4
CCU_CAN_ID = 0x594

NTP_EPOCH_OFFSET = 2208988800


@dataclass
class SyncMessage:
    msg_type: int
    crc: int
    sequence_cnt: int
    time_domain: int
    ovs: int
    sgw: int
    sync_time: int


def parse_adas(data: bytes) -> SyncMessage:
    """Parse ADAS_SYNCTime_500ms format.

    Byte 0: Type
    Byte 1: CRC
    Byte 2: TimeDomain[7:4] | SequenceCnt[3:0]
    Byte 3: Reserved[7:3] | SGW[2] | OVS[1:0]
    Bytes 4-7: SyncTime (big endian)
    """
    return SyncMessage(
        msg_type=data[0],
        crc=data[1],
        time_domain=(data[2] >> 4) & 0x0F,
        sequence_cnt=data[2] & 0x0F,
        sgw=(data[3] >> 2) & 0x01,
        ovs=data[3] & 0x03,
        sync_time=struct.unpack(">I", data[4:8])[0],
    )


def parse_ccu(data: bytes) -> SyncMessage:
    """Parse CCU_SYNCTime_500ms format.

    Byte 0: Type
    Byte 1: CRC
    Byte 2: SequenceCnt[7:4] | TimeDomain[3:0]
    Byte 3: OVS[7:6] | SGW[5] | Reserved[4:0]
    Bytes 4-7: SyncTime (big endian)
    """
    return SyncMessage(
        msg_type=data[0],
        crc=data[1],
        sequence_cnt=(data[2] >> 4) & 0x0F,
        time_domain=data[2] & 0x0F,
        ovs=(data[3] >> 6) & 0x03,
        sgw=(data[3] >> 5) & 0x01,
        sync_time=struct.unpack(">I", data[4:8])[0],
    )


PARSERS = {"adas": (ADAS_CAN_ID, parse_adas), "ccu": (CCU_CAN_ID, parse_ccu)}


class TimeKeeper:
    """Maintains synchronized time from CAN SYNC/FUP message pairs."""

    def __init__(self, epoch_offset: int = 0):
        self._lock = threading.Lock()
        self._epoch_offset = epoch_offset
        self._last_sync: Optional[SyncMessage] = None
        self._sync_seconds: int = 0
        self._sync_nanoseconds: int = 0
        self._sync_mono: float = 0.0
        self._synchronized = False
        self._update_count = 0

    @property
    def synchronized(self) -> bool:
        with self._lock:
            return self._synchronized

    @property
    def update_count(self) -> int:
        with self._lock:
            return self._update_count

    def on_message(self, msg: SyncMessage):
        if msg.msg_type == SYNC_TYPE:
            self._on_sync(msg)
        elif msg.msg_type == FUP_TYPE:
            self._on_fup(msg)
        else:
            log.debug("Unknown message type: 0x%02X", msg.msg_type)

    def _on_sync(self, msg: SyncMessage):
        with self._lock:
            self._last_sync = msg
            log.debug(
                "SYNC received: SC=%d seconds=%d",
                msg.sequence_cnt,
                msg.sync_time,
            )

    def _on_fup(self, msg: SyncMessage):
        with self._lock:
            if self._last_sync is None:
                log.warning("FUP received without prior SYNC, discarding")
                return
            if msg.sequence_cnt != self._last_sync.sequence_cnt:
                log.warning(
                    "FUP SC=%d does not match SYNC SC=%d, discarding",
                    msg.sequence_cnt,
                    self._last_sync.sequence_cnt,
                )
                self._last_sync = None
                return

            seconds = (msg.ovs << 32) | self._last_sync.sync_time
            seconds += self._epoch_offset
            nanoseconds = msg.sync_time

            self._sync_seconds = seconds
            self._sync_nanoseconds = nanoseconds
            self._sync_mono = time.monotonic()
            self._synchronized = True
            self._update_count += 1
            self._last_sync = None

            log.info(
                "Time updated: %d.%09d (SC=%d, SGW=%d, update #%d)",
                seconds,
                nanoseconds,
                msg.sequence_cnt,
                msg.sgw,
                self._update_count,
            )

    def get_time(self) -> tuple[int, int]:
        """Returns (unix_seconds, nanoseconds) interpolated from the last CAN update."""
        with self._lock:
            if not self._synchronized:
                return (0, 0)
            elapsed = time.monotonic() - self._sync_mono
            elapsed_ns = int(elapsed * 1_000_000_000)
            total_ns = self._sync_nanoseconds + elapsed_ns
            extra_sec, ns = divmod(total_ns, 1_000_000_000)
            return (self._sync_seconds + extra_sec, ns)

    def get_reference_time(self) -> tuple[int, int]:
        """Returns the exact time of the last SYNC/FUP update (no interpolation)."""
        with self._lock:
            if not self._synchronized:
                return (0, 0)
            return (self._sync_seconds, self._sync_nanoseconds)


def unix_to_ntp(seconds: int, nanoseconds: int) -> tuple[int, int]:
    ntp_sec = seconds + NTP_EPOCH_OFFSET
    ntp_frac = (nanoseconds << 32) // 1_000_000_000
    return (ntp_sec & 0xFFFFFFFF, ntp_frac & 0xFFFFFFFF)


class NTPServer:
    """Minimal NTP server that responds with CAN-synchronized time."""

    def __init__(self, time_keeper: TimeKeeper, host: str, port: int, stratum: int):
        self._tk = time_keeper
        self._host = host
        self._port = port
        self._stratum = stratum
        self._sock: Optional[socket.socket] = None
        self._running = False

    def start(self):
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self._sock.bind((self._host, self._port))
        self._sock.settimeout(1.0)
        self._running = True
        t = threading.Thread(target=self._serve, daemon=True)
        t.start()
        log.info("NTP server listening on %s:%d", self._host, self._port)

    def stop(self):
        self._running = False
        if self._sock:
            self._sock.close()

    def _serve(self):
        while self._running:
            try:
                data, addr = self._sock.recvfrom(256)
            except socket.timeout:
                continue
            except OSError:
                break
            if len(data) < 48:
                continue
            try:
                resp = self._build_response(data)
                self._sock.sendto(resp, addr)
                log.debug("NTP response sent to %s:%d", *addr)
            except Exception:
                log.exception("Error building NTP response")

    def _build_response(self, request: bytes) -> bytes:
        client_version = (request[0] >> 3) & 0x07
        if client_version < 1:
            client_version = 4

        origin_ts = struct.unpack("!Q", request[40:48])[0]

        rx_sec, rx_ns = self._tk.get_time()
        ref_sec, ref_ns = self._tk.get_reference_time()

        synchronized = self._tk.synchronized

        li = 0 if synchronized else 3
        vn = client_version
        mode = 4
        flags = (li << 6) | (vn << 3) | mode

        stratum = self._stratum if synchronized else 0
        poll = 4
        precision = -18  # ~4us

        root_delay = 0
        root_dispersion = 0x00010000 if synchronized else 0x00100000
        ref_id = b"PCAN"

        ref_ntp = unix_to_ntp(ref_sec, ref_ns)
        rx_ntp = unix_to_ntp(rx_sec, rx_ns)

        tx_sec, tx_ns = self._tk.get_time()
        tx_ntp = unix_to_ntp(tx_sec, tx_ns)

        return struct.pack(
            "!BBbbII4sQQQQ",
            flags,
            stratum,
            poll,
            precision,
            root_delay,
            root_dispersion,
            ref_id,
            (ref_ntp[0] << 32) | ref_ntp[1],
            origin_ts,
            (rx_ntp[0] << 32) | rx_ntp[1],
            (tx_ntp[0] << 32) | tx_ntp[1],
        )


def can_receiver(bus: can.BusABC, can_id: int, parser, time_keeper: TimeKeeper):
    log.info("CAN receiver started, listening for ID 0x%03X", can_id)
    while True:
        try:
            msg = bus.recv(timeout=1.0)
        except can.CanError as e:
            log.error("CAN receive error: %s", e)
            continue
        if msg is None:
            continue
        if msg.arbitration_id != can_id:
            continue
        if msg.dlc < 8:
            log.warning("Short CAN frame (DLC=%d), skipping", msg.dlc)
            continue
        try:
            parsed = parser(msg.data)
            time_keeper.on_message(parsed)
        except Exception:
            log.exception("Error parsing CAN message")


def status_printer(time_keeper: TimeKeeper):
    while True:
        time.sleep(5)
        if time_keeper.synchronized:
            sec, ns = time_keeper.get_time()
            utc = time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(sec))
            log.info(
                "Status: synced, time=%s.%09d UTC, updates=%d",
                utc,
                ns,
                time_keeper.update_count,
            )
        else:
            log.info("Status: waiting for SYNC/FUP pair...")


def main():
    parser = argparse.ArgumentParser(
        description="CAN Time Sync to NTP Server",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""\
examples:
  %(prog)s --source adas
  %(prog)s --source ccu --ntp-port 10123
  %(prog)s --source adas --channel PCAN_USBBUS2 --bitrate 250000

chrony config:
  server 127.0.0.1 port 10123 minpoll 0 maxpoll 0
""",
    )
    parser.add_argument(
        "--source",
        choices=["adas", "ccu"],
        required=True,
        help="CAN message source: adas (ID 0x5A4) or ccu (ID 0x594)",
    )
    parser.add_argument(
        "--channel",
        default="PCAN_USBBUS1",
        help="PCAN channel (default: PCAN_USBBUS1)",
    )
    parser.add_argument(
        "--bitrate",
        type=int,
        default=500000,
        help="CAN bitrate in bps (default: 500000)",
    )
    parser.add_argument(
        "--ntp-host",
        default="127.0.0.1",
        help="NTP server bind address (default: 127.0.0.1)",
    )
    parser.add_argument(
        "--ntp-port",
        type=int,
        default=123,
        help="NTP server port (default: 123, requires admin)",
    )
    parser.add_argument(
        "--stratum",
        type=int,
        default=2,
        help="NTP stratum level (default: 2)",
    )
    parser.add_argument(
        "--epoch-offset",
        type=int,
        default=0,
        help="Seconds to add to SyncTime to get Unix epoch (default: 0)",
    )
    parser.add_argument(
        "--interface",
        default="pcan",
        help="python-can interface (default: pcan)",
    )
    parser.add_argument(
        "-v",
        "--verbose",
        action="store_true",
        help="Enable debug logging",
    )

    args = parser.parse_args()

    logging.basicConfig(
        level=logging.DEBUG if args.verbose else logging.INFO,
        format="%(asctime)s %(levelname)-5s %(message)s",
        datefmt="%H:%M:%S",
    )

    can_id, parse_fn = PARSERS[args.source]
    log.info(
        "Source: %s (CAN ID 0x%03X), Channel: %s, Bitrate: %d",
        args.source.upper(),
        can_id,
        args.channel,
        args.bitrate,
    )

    tk = TimeKeeper(epoch_offset=args.epoch_offset)

    ntp = NTPServer(tk, args.ntp_host, args.ntp_port, args.stratum)
    ntp.start()

    threading.Thread(target=status_printer, args=(tk,), daemon=True).start()

    try:
        bus = can.Bus(
            interface=args.interface,
            channel=args.channel,
            bitrate=args.bitrate,
        )
    except Exception as e:
        log.error("Failed to open CAN bus: %s", e)
        log.info("Make sure PCAN drivers are installed and hardware is connected.")
        raise SystemExit(1)

    log.info("CAN bus opened successfully")

    try:
        can_receiver(bus, can_id, parse_fn, tk)
    except KeyboardInterrupt:
        log.info("Shutting down...")
    finally:
        ntp.stop()
        bus.shutdown()


if __name__ == "__main__":
    main()
