# tutuicmptunnel Communication Flow

[English](./communication_flow.md) | [简体中文](./communication_flow_zh-CN.md)

This document describes the data-plane flow of the eBPF implementation: how a UDP packet becomes ICMP through the tunnel, and how the response becomes UDP again.

## 1. Core Data Structures

### Server

- `user_map[uid]`: static configuration for each UID (read-only during ingress)
  - `address`: allowed client source IP (stored as IPv6; IPv4 uses the v4-mapped form)
  - `dport`: local target UDP service port on the server
  - `comment`: free-form note
  - `icmp_id`: kept for compatibility; **not updated or used by the data path**
- `session_map[(address, sport, dport)]`: one entry per active session (BPF LRU hash map)
  - key:
    - `address`: client address
    - `sport`: the `icmp_id` actually used by this flow (possibly rewritten by NAT to X)
    - `dport`: target UDP port on the server
  - value:
    - `uid`: owning user
    - `age`: last activity time (used for expiration)
    - `client_sport`: original client UDP source port from `icmp_seq` (P)
- Expired sessions are removed by the BPF GC timer (or by `tuctl reaper` when built with `DISABLE_BPF_TIMER`); server egress also deletes and drops a packet when its matched entry is expired or its user was removed.
- When `tuctl server-add` changes a user's address or port, or `tuctl server-del` removes a user, `tuctl` purges that UID's stale `session_map` entries.

### Client

- `egress_peer_map[(server_ip, server_udp_port)]`: outbound rule → `uid` + comment
- `ingress_peer_map[(server_ip, uid)]`: inbound rule → server UDP port

## 2. A Full Round Trip

Assume:

- The client application sends from local UDP source port `P` to server `S:9000`;
- The target service on the server listens on UDP `9000`;
- An intermediate NAT rewrites the client `icmp_id` from `P` to `X` and usually leaves `icmp_seq` unchanged (still `P`).

### Step 1: Client sends UDP → ICMP Echo Request

**Client egress (UDP → ICMP)**

1. Look up `(S, 9000)` in `egress_peer_map` to get `uid`.
2. Replace the 8-byte UDP header in place with a new ICMP Echo Request header:
   - IPv4 uses `Echo Request (8)`; IPv6 uses `ICMPv6 Echo Request (128)`
   - `code = uid`
   - `icmp_id = udp->source = P`
   - `icmp_seq = udp->source = P`
3. Change the IP protocol field to ICMP / ICMPv6 (and update the IPv4 header checksum).
4. Recompute the ICMP checksum (or let TX checksum offload do it).

After NAT, the server sees:

- source IP: client public IP
- `icmp_id = X`
- `icmp_seq = P` (normally unchanged)

### Step 2: Server receives ICMP → forwards to local UDP service

**Server ingress (ICMP → UDP)**

1. Validate:
   - IP version matches the L4 protocol (IPv4 must be ICMP, IPv6 must be ICMPv6)
   - Non-first IPv4 fragments are passed through unchanged; matched fragmented IPv4 packets are dropped
   - `type = Echo Request`
   - `code = uid` and `user_map[uid]` exists
   - source IP equals `user->address`
2. Write a session entry using this packet's `icmp_id = X` and `icmp_seq = P`:
   - `session_key = (address, sport = X, dport = user->dport)`
   - `session_value = { uid, age = now, client_sport = P }`
   - **does not touch `user_map`'s `icmp_id`**
3. Rebuild the UDP header:
   - source port = this packet's `icmp_id = X` (the NAT-visible identifier, used as the reply destination port)
   - destination port = `user->dport = 9000`
   - length = `8 + payload_len`
4. Compute the UDP checksum (if it folds to zero, write `0xffff` per RFC 768), then deliver it to the local UDP stack for validation.

The local UDP service sees a UDP packet from "client public IP:X".

### Step 3: Local service replies → ICMP Echo Reply

The local service sends its reply from UDP `9000` to "client public IP:X".

**Server egress (UDP → ICMP)**

1. Non-first IPv4 fragments without a UDP header are passed through unchanged.
2. Build the lookup key from the reply:
   - `address = ipv4/ipv6 daddr` (client public IP)
   - `sport = udp->dest = X`
   - `dport = udp->source = 9000`
   and look it up in `session_map`.
3. If no entry matches: treat it as unrelated UDP and accept unchanged (`TC_ACT_OK`).
4. If matched, validate:
   - IPv4 fragments are dropped (`TC_ACT_SHOT`)
   - `check_age()`: expired entry is deleted and the packet is dropped (`TC_ACT_SHOT`)
   - `user_map[uid]`: missing/deleted user causes `TC_ACT_SHOT`
5. Build the ICMP Echo Reply:
   - IPv4 `Echo Reply (0)` / IPv6 `ICMPv6 Echo Reply (129)`
   - `code = uid`
   - **`icmp_id = session's sport = X`** (this session's own id)
   - **`icmp_seq = session's client_sport = P`**
6. Overwrite the L4 header, change protocol, recompute the ICMP checksum.
7. Send to the client public IP.

### Step 4: Client receives ICMP → restores UDP

**Client ingress (ICMP → UDP)**

1. Non-first IPv4 fragments are passed through unchanged.
2. Validate `type = Echo Reply`.
3. Look up `(source address = server IP, code = uid)` in `ingress_peer_map` to get `server_udp_port`.
   - Client ingress **does not use `icmp_id`**; it matches only on `code` (UID) and source address.
   - Fragmented packets matching a peer are dropped.
4. Rebuild the UDP header:
   - source port = `server_udp_port` from `ingress_peer_map` (server-side peer port)
   - **destination port = `icmp_seq = P`** (the original client source port)
5. Compute the UDP checksum, then deliver to the local UDP stack.
6. Deliver to the application socket bound to local port `P`.

## 3. Field Mapping

| Stage | ICMP field | Meaning |
| ---- | ---- | ---- |
| Client egress | `code = uid` | Server `user_map` lookup key |
| Client egress | `icmp_id = P` | Local UDP source port (NAT may rewrite to X) |
| Client egress | `icmp_seq = P` | Original UDP source port (NAT normally leaves it) |
| Server ingress | `icmp_id = X` | Stored in `session_key.sport`; rebuilt UDP source port |
| Server ingress | `icmp_seq = P` | Stored in `session_value.client_sport` |
| Server egress | `icmp_id = session.sport (X)` | Fills back this session's NAT-visible id |
| Server egress | `icmp_seq = session.client_sport (P)` | Fills back the original client UDP source port |
| Client ingress | `code = uid` | Looks up `ingress_peer_map` |
| Client ingress | `icmp_seq = P` | Rebuilt UDP destination port (local application port) |

## 4. Boundaries and Constraints

- **Multiple UDP source ports on one client host**: one UID can be shared. Each flow has its own entry in `session_map` keyed by its `sport`; replies carry each flow's own id; client ingress restores the local port via `seq`.
- **Multiple client devices**: as documented in the WireGuard guide, assign a unique UID per device, because `user_map` stores one address/port/comment configuration per UID.
- **UID 0**: avoid UID 0. Ordinary ICMP Echo Reply packets also use code 0, so a UID-0 client matches normal ping replies from the server and converts them into UDP; use 1 ~ 255 instead.
- **NAT rewrites `icmp_id`**: does not affect correctness; the server records the id it sees and uses the same id in replies.
- **UDP source port 0 / ICMP `seq=0`**: treated as unused/reserved; ingress rejects `seq == 0` and `tuctl` port parsing rejects 0.
- **IPv4 UDP checksum=0**: legal ("no checksum") and allowed by egress; IPv6 still requires a nonzero checksum.
- **IPv4 fragmentation**: non-first fragments are passed through untouched; fragments that hit a tunnel lookup are dropped because the L4 header was rewritten. GSO packets are not supported and are dropped.
- **kmod interoperability**: the ICMP data-plane wire format between server and client stays compatible with `tutuicmptunnel-kmod`, so each side can be upgraded independently.
