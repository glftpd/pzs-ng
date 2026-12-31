#!/usr/bin/env python3
"""
IRC Notification Script for pzs-ng CI/CD on EFnet (#pzs-ng and #glftpd).
Connects to an EFnet server, joins the configured channel(s), posts commit and
build status messages, and cleanly disconnects.
"""

import json
import os
import random
import socket
import ssl
import subprocess
import sys
import time

# Known active EFnet servers to try in randomized order
EFNET_SERVERS = [
    ("irc.underworld.no", 6667, False),
    ("irc.efnet.nl", 6667, False),
    ("irc.deft.com", 6667, False),
    ("irc.colosolutions.net", 6667, False),
    ("irc.homelien.no", 6667, False),
    ("irc.swepipe.se", 6667, False),
    ("irc.prison.net", 6667, False),
    ("irc.choopa.net", 6667, False),
    ("irc.efnet.org", 6667, False),
    ("irc.underworld.no", 6697, True),
    ("irc.efnet.nl", 6697, True),
    ("irc.deft.com", 6697, True),
]

ALLOWED_REPOSITORY = "glftpd/pzs-ng"
DEFAULT_CHANNELS = "#pzs-ng,#glftpd"


def format_status(status: str) -> str:
    status_lower = status.lower()
    if status_lower == "success":
        return "\x0303SUCCESS\x03"       # Green
    if status_lower in ("failure", "failed"):
        return "\x0304FAILED\x03"        # Red
    if status_lower in ("cancelled", "canceled"):
        return "\x0304CANCELLED\x03"     # Red
    if status_lower == "skipped":
        return "\x0307SKIPPED\x03"       # Orange
    return f"\x0314{status.upper()}\x03"  # Grey


def load_event_payload() -> dict:
    event_path = os.environ.get("GITHUB_EVENT_PATH")
    if event_path and os.path.isfile(event_path):
        try:
            with open(event_path, "r", encoding="utf-8") as f:
                return json.load(f)
        except Exception as e:
            print(f"Warning: Failed to read GITHUB_EVENT_PATH ({event_path}): {e}")
    return {}


def parse_channels(channels_raw: str, keys_raw: str) -> list:
    """Return list of (channel, key) tuples from comma-separated env values."""
    channels = [c.strip() for c in channels_raw.split(",") if c.strip()]
    keys = [k.strip() for k in keys_raw.split(",")] if keys_raw else []
    result = []
    for i, ch in enumerate(channels):
        key = keys[i] if i < len(keys) else ""
        result.append((ch, key))
    return result


def build_messages() -> list:
    author = os.environ.get("COMMIT_AUTHOR", "")
    branch = os.environ.get("COMMIT_BRANCH", "")
    sha = os.environ.get("COMMIT_SHA", "")[:7]
    commit_msg = os.environ.get("COMMIT_MSG", "").strip().split("\n")[0]
    commit_url = os.environ.get("COMMIT_URL", "")

    # Fallbacks via git if env vars are empty (e.g. on workflow_dispatch)
    if not author:
        try:
            author = subprocess.check_output(["git", "log", "-1", "--format=%an"], text=True).strip()
        except Exception:
            author = "Unknown"

    if not branch:
        try:
            branch = subprocess.check_output(["git", "rev-parse", "--abbrev-ref", "HEAD"], text=True).strip()
        except Exception:
            branch = "master"

    if not sha:
        try:
            sha = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()[:7]
        except Exception:
            sha = ""

    if not commit_msg:
        try:
            commit_msg = subprocess.check_output(["git", "log", "-1", "--format=%s"], text=True).strip()
        except Exception:
            commit_msg = "Build update"

    if not commit_url and sha:
        repo = os.environ.get("GITHUB_REPOSITORY", ALLOWED_REPOSITORY)
        commit_url = f"https://github.com/{repo}/commit/{sha}"

    event_data = load_event_payload()
    raw_commits = event_data.get("commits", [])
    compare_url = os.environ.get("COMPARE_URL") or event_data.get("compare", "")
    pusher = (
        event_data.get("pusher", {}).get("name")
        or event_data.get("sender", {}).get("login")
        or author
    )

    commits = []
    for c in raw_commits:
        c_sha = (c.get("id") or "")[:7]
        c_msg = (c.get("message") or "").strip().split("\n")[0]
        c_auth = (
            c.get("author", {}).get("name")
            or c.get("author", {}).get("username")
            or pusher
            or author
        )
        c_url = c.get("url") or ""
        if c_sha:
            commits.append({
                "sha": c_sha,
                "author": c_auth,
                "message": c_msg,
                "url": c_url,
            })

    messages = []
    if len(commits) > 1:
        head_line = f"\x02[pzs-ng]\x0f \x02{pusher}\x0f pushed \x02{len(commits)}\x0f commits to \x02{branch}\x0f"
        if compare_url:
            head_line += f": {compare_url}"
        messages.append(head_line)

        max_show = 5
        for c in commits[:max_show]:
            line = f"\x02[pzs-ng]\x0f \x0312{c['sha']}\x03 \x02{c['author']}\x0f: {c['message']}"
            if not compare_url and c["url"]:
                line += f" - {c['url']}"
            messages.append(line)

        if len(commits) > max_show:
            messages.append(f"\x02[pzs-ng]\x0f ... and {len(commits) - max_show} more commits")
    else:
        c_author = commits[0]["author"] if commits else author
        c_sha = commits[0]["sha"] if commits else sha
        c_msg = commits[0]["message"] if commits else commit_msg
        c_url = commits[0]["url"] if commits else commit_url
        messages.append(
            f"\x02[pzs-ng]\x0f Commit by \x02{c_author}\x0f on \x02{branch}\x0f: "
            f"{c_msg} (\x0312{c_sha}\x03) - {c_url}"
        )

    tests_status = os.environ.get("TESTS_STATUS", "unknown")
    builds_status = os.environ.get("BUILDS_STATUS", "unknown")
    run_url = os.environ.get("RUN_URL", "")

    msg_build = (
        f"\x02[pzs-ng]\x0f CI: "
        f"Tests: {format_status(tests_status)} | "
        f"Builds: {format_status(builds_status)}"
    )
    if run_url:
        msg_build += f" - {run_url}"
    messages.append(msg_build)

    return messages


def send_irc_notification(host: str, port: int, use_ssl: bool, channel_specs: list, messages: list) -> bool:
    print(f"Connecting to {host}:{port} (SSL={use_ssl})...")
    raw_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    raw_sock.settimeout(12.0)

    try:
        if use_ssl:
            ctx = ssl.create_default_context()
            ctx.minimum_version = ssl.TLSVersion.TLSv1_2
            ctx.check_hostname = False
            ctx.verify_mode = ssl.CERT_NONE
            sock = ctx.wrap_socket(raw_sock, server_hostname=host)
        else:
            sock = raw_sock

        sock.connect((host, port))
    except Exception as e:
        print(f"Failed to connect to {host}:{port}: {e}")
        try:
            raw_sock.close()
        except Exception:
            pass
        return False

    nick = f"pzsbot_{random.randint(1000, 9999)}"
    chan_map = {ch.lower(): ch for ch, _ in channel_specs}

    try:
        sock.sendall(f"NICK {nick}\r\n".encode("utf-8"))
        sock.sendall(f"USER {nick} 0 * :pzs-ng CI Bot\r\n".encode("utf-8"))

        registered = False
        registered_at = 0.0
        joined_chans = set()
        failed_chans = set()
        send_failed_chans = set()
        sent = False
        link_closed = False
        buffer = ""
        start_time = time.time()

        while time.time() - start_time < 35.0:
            try:
                data = sock.recv(4096)
                if not data:
                    print("Connection closed by server.")
                    break
                buffer += data.decode("utf-8", errors="replace")
            except socket.timeout:
                if registered and not sent:
                    # Timeout waiting for remaining JOINs: proceed with whatever joined
                    for ch_l in chan_map:
                        if ch_l not in failed_chans:
                            joined_chans.add(ch_l)
                else:
                    continue

            lines = buffer.split("\r\n")
            buffer = lines.pop()

            for line in lines:
                line = line.strip()
                if not line:
                    continue

                if line.startswith("PING"):
                    pong_arg = line.split("PING ", 1)[1]
                    sock.sendall(f"PONG {pong_arg}\r\n".encode("utf-8"))

                parts = line.split()
                if len(parts) >= 2:
                    cmd = parts[1]

                    # 001 = RPL_WELCOME
                    if cmd == "001":
                        registered = True
                        registered_at = time.time()
                        chan_list = ", ".join(ch for ch, _ in channel_specs)
                        print(f"Registered on {host}. Joining {chan_list}...")
                        for ch, key in channel_specs:
                            join_cmd = f"JOIN {ch} {key}\r\n" if key else f"JOIN {ch}\r\n"
                            sock.sendall(join_cmd.encode("utf-8"))

                    # 433 = ERR_NICKNAMEINUSE, 432 = ERR_ERRONEUSNICKNAME
                    elif cmd in ("433", "432"):
                        nick = f"pzs_{random.randint(10000, 99999)}"
                        sock.sendall(f"NICK {nick}\r\n".encode("utf-8"))

                    # 366 = RPL_ENDOFNAMES (<nick> <channel> :End of /NAMES list.)
                    elif cmd == "366" and len(parts) >= 4:
                        ch_l = parts[3].lstrip(":").lower()
                        if ch_l in chan_map:
                            joined_chans.add(ch_l)

                    # JOIN echo
                    elif cmd == "JOIN" and registered and len(parts) >= 3:
                        ch_l = parts[2].lstrip(":").lower()
                        if ch_l in chan_map:
                            joined_chans.add(ch_l)

                    # Channel join errors: full, invite-only, banned, bad key, need regged nick
                    elif cmd in ("471", "473", "474", "475", "477"):
                        print(f"Failed to join channel on {host}: {line}")
                        if len(parts) >= 4:
                            ch_l = parts[3].lstrip(":").lower()
                            if ch_l in chan_map:
                                failed_chans.add(ch_l)

                    # 404 = ERR_CANNOTSENDTOCHAN
                    elif cmd == "404":
                        print(f"Cannot send to channel on {host}: {line}")
                        if len(parts) >= 4:
                            send_failed_chans.add(parts[3].lstrip(":").lower())

                if "ERROR :Closing Link" in line:
                    print(f"Server closed link: {line}")
                    link_closed = True
                    break

            if link_closed:
                break

            all_resolved = len(joined_chans | failed_chans) >= len(chan_map)
            timed_out_join = registered and (time.time() - registered_at >= 6.0)

            if registered and not sent and (all_resolved or timed_out_join):
                targets = [
                    ch for ch, _ in channel_specs
                    if ch.lower() in joined_chans or (timed_out_join and ch.lower() not in failed_chans)
                ]
                if not targets:
                    print(f"Could not join any target channel on {host}.")
                    sock.sendall(b"QUIT :Done\r\n")
                    break

                time.sleep(1.0)
                for ch in targets:
                    for msg in messages:
                        print(f"Sending to {ch}: {msg}")
                        sock.sendall(f"PRIVMSG {ch} :{msg}\r\n".encode("utf-8"))
                        time.sleep(0.5)

                # Brief drain to detect immediate 404 ERR_CANNOTSENDTOCHAN errors
                sock.settimeout(1.5)
                try:
                    drain = sock.recv(4096).decode("utf-8", errors="replace")
                    for dline in drain.split("\r\n"):
                        dparts = dline.split()
                        if len(dparts) >= 4 and dparts[1] == "404":
                            print(f"Cannot send to channel on {host}: {dline}")
                            send_failed_chans.add(dparts[3].lstrip(":").lower())
                except socket.timeout:
                    pass

                sock.sendall(b"QUIT :Done\r\n")
                delivered = [ch for ch in targets if ch.lower() not in send_failed_chans]
                if delivered:
                    print(f"Delivered to: {', '.join(delivered)}")
                sent = len(delivered) > 0
                time.sleep(0.5)
                break

        sock.close()
        return sent
    except Exception as e:
        print(f"Error during IRC session with {host}: {e}")
        try:
            sock.close()
        except Exception:
            pass
        return False


def should_skip_announcement() -> tuple:
    """Return (should_skip, reason) so downstream forks do not announce to EFnet."""
    repo = os.environ.get("GITHUB_REPOSITORY", "").strip()
    if repo and repo.lower() != ALLOWED_REPOSITORY.lower():
        return True, f"GITHUB_REPOSITORY is '{repo}' (expected '{ALLOWED_REPOSITORY}')"

    event_data = load_event_payload()
    repo_info = event_data.get("repository") or {}
    event_repo = (repo_info.get("full_name") or "").strip()
    if event_repo and event_repo.lower() != ALLOWED_REPOSITORY.lower():
        return True, f"event repository is '{event_repo}' (expected '{ALLOWED_REPOSITORY}')"

    return False, ""


def main():
    skip, reason = should_skip_announcement()
    if skip:
        print(f"Skipping IRC notification: {reason}.")
        sys.exit(0)

    channels_raw = os.environ.get("IRC_CHANNEL", DEFAULT_CHANNELS)
    keys_raw = os.environ.get("IRC_CHANNEL_KEY", "")
    channel_specs = parse_channels(channels_raw, keys_raw)
    if not channel_specs:
        print("No IRC channels configured; skipping.")
        sys.exit(0)

    messages = build_messages()

    print(f"Target Channels: {', '.join(ch for ch, _ in channel_specs)}")
    print("Messages to send:")
    for m in messages:
        print(f"  {m}")

    success = False
    servers = list(EFNET_SERVERS)
    random.shuffle(servers)

    for host, port, use_ssl in servers:
        try:
            if send_irc_notification(host, port, use_ssl, channel_specs, messages):
                print(f"Successfully posted notification via {host}!")
                success = True
                break
        except Exception as e:
            print(f"Unexpected error with {host}: {e}")

    if not success:
        print("Warning: Could not deliver IRC notification to any EFnet server.")
        sys.exit(0)


if __name__ == "__main__":
    main()
