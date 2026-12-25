# tutuicmptunnel 通信流程（中文说明）

[English](./communication_flow.md) | [简体中文](./communication_flow_zh-CN.md)

本文描述 eBPF 实现下的完整数据面流程：一个 UDP 报文如何变成 ICMP 穿过隧道，响应又如何变回 UDP。

## 1. 核心数据结构

### 服务端

- `user_map[uid]`：每个 UID 的静态配置（ingress 阶段只读）
  - `address`：允许的客户端源 IP（统一为 IPv6，IPv4 使用 v4-mapped 形式）
  - `dport`：服务端本地目标 UDP 服务端口
  - `comment`：备注
  - `icmp_id`：为兼容保留，**数据面不再更新或使用**
- `session_map[(address, sport, dport)]`：每个活跃会话一条记录（BPF LRU hash map）
  - key：
    - `address`：客户端地址
    - `sport`：该流实际使用的 `icmp_id`（可能是经过 NAT 改写后的值 X）
    - `dport`：服务端目标 UDP 端口
  - value：
    - `uid`：所属用户
    - `age`：最近活跃时间（用于过期淘汰）
    - `client_sport`：客户端原始 UDP 源端口，来自 `icmp_seq`（P）
- 过期会话由 BPF GC 定时器清理（使用 `DISABLE_BPF_TIMER` 构建时可用 `tuctl reaper`）；服务端 egress 命中过期会话或对应用户已删除时也会删除条目并丢弃当前包。
- `tuctl server-add` 修改用户地址/端口，或 `tuctl server-del` 删除用户后，`tuctl` 会清理该 UID 的旧 `session_map` 条目。

### 客户端

- `egress_peer_map[(server_ip, server_udp_port)]`：出向规则 → `uid` + 备注
- `ingress_peer_map[(server_ip, uid)]`：入向规则 → 服务器 UDP 端口

## 2. 一次完整往返

假设：

- 客户端应用从本地 UDP 源端口 `P` 发往服务器 `S:9000`；
- 服务器上目标服务监听 UDP `9000`；
- 中间 NAT 把客户端 ICMP `id` 从 `P` 改写为 `X`，通常不改 `icmp_seq`（仍为 `P`）。

### 步骤 1：客户端发出 UDP → ICMP Echo Request

**客户端 egress（UDP → ICMP）**

1. 用 `(S, 9000)` 查 `egress_peer_map` 得到 `uid`。
2. 在原来 8 字节 UDP 头位置覆盖构造 ICMP Echo Request：
   - IPv4 用 `Echo Request (8)`，IPv6 用 `ICMPv6 Echo Request (128)`
   - `code = uid`
   - `icmp_id = udp->source = P`
   - `icmp_seq = udp->source = P`
3. IP 协议字段改为 ICMP / ICMPv6（IPv4 同步修正 IP 头校验和）。
4. 重新计算 ICMP 校验和（或交给硬件 offload）。

经过 NAT 后，服务器收到的报文：

- 源 IP：客户端公网 IP
- `icmp_id = X`
- `icmp_seq = P`（通常不变）

### 步骤 2：服务器收到 ICMP → 转发给本地 UDP 服务

**服务端 ingress（ICMP → UDP）**

1. 校验：
   - IP 版本与 L4 协议匹配（IPv4 必须 ICMP，IPv6 必须 ICMPv6）
   - 非首片 IPv4 分片原样放行；命中隧道的 IPv4 分片直接丢弃
   - `type = Echo Request`
   - `code = uid`，且 `user_map[uid]` 存在
   - 源 IP 等于 `user->address`
2. 使用**当前包**的 `icmp_id = X` 和 `icmp_seq = P` 写入会话表：
   - `session_key = (address, sport = X, dport = user->dport)`
   - `session_value = { uid, age = now, client_sport = P }`
   - **不修改 `user_map` 里的 `icmp_id`**
3. 重建 UDP 头：
   - 源端口 = 当前包的 `icmp_id = X`（NAT 后的标识，作为本机会话的回包目的端口）
   - 目的端口 = `user->dport = 9000`
   - 长度 = `8 + payload_len`
4. 计算 UDP 校验和（结果若为 0 按 RFC 768 写为 `0xffff`），交给本机 UDP 栈验证和投递。

本地 UDP 服务看到的是：来自“客户端公网 IP:X”的 UDP 包。

### 步骤 3：本地服务回包 → ICMP Echo Reply

本地服务从 UDP `9000` 回包给“客户端公网 IP:X”。

**服务端 egress（UDP → ICMP）**

1. 不含 UDP 头的非首片 IPv4 分片原样放行。
2. 用回包构造查找键：
   - `address = ipv4/ipv6 daddr`（客户端公网 IP）
   - `sport = udp->dest = X`
   - `dport = udp->source = 9000`
   查 `session_map`。
3. 若未命中：视为无关 UDP，原样放行（`TC_ACT_OK`）。
4. 命中后检查：
   - IPv4 分片直接丢弃（`TC_ACT_SHOT`）
   - `check_age()`：会话过期则删除条目并丢弃当前包（`TC_ACT_SHOT`）
   - `user_map[uid]`：用户不存在/已删除则丢弃（`TC_ACT_SHOT`）
5. 构造 ICMP Echo Reply：
   - IPv4 `Echo Reply (0)` / IPv6 `ICMPv6 Echo Reply (129)`
   - `code = uid`
   - **`icmp_id = session 的 sport = X`**（该会话自己的 id）
   - **`icmp_seq = session 的 client_sport = P`**
6. 覆盖 L4 头、改协议、重算 ICMP 校验和。
7. 发往客户端公网 IP。

### 步骤 4：客户端收到 ICMP → 还原 UDP

**客户端 ingress（ICMP → UDP）**

1. 非首片 IPv4 分片原样放行。
2. 校验 `type = Echo Reply`。
3. 用 `(源地址 = 服务器 IP, code = uid)` 查 `ingress_peer_map`，得到 `server_udp_port`。
   - 客户端 ingress **不使用 `icmp_id`**，只使用 `code`（UID）和源地址做匹配。
   - 命中 peer 的分片报文会被丢弃。
4. 重建 UDP 头：
   - 源端口 = `ingress_peer_map` 中的 `server_udp_port`（服务器对端端口）
   - **目的端口 = `icmp_seq = P`**（客户端原始源端口）
5. 计算 UDP 校验和，交给本机 UDP 栈。
6. 投递到监听/绑定在本地端口 `P` 的应用 socket。

## 3. 字段对应关系

| 阶段 | ICMP 字段 | 对应含义 |
| ---- | ---- | ---- |
| 客户端 egress | `code = uid` | 服务器 `user_map` 查找键 |
| 客户端 egress | `icmp_id = P` | 本机 UDP 源端口（NAT 可能改为 X） |
| 客户端 egress | `icmp_seq = P` | 原始 UDP 源端口（NAT 通常不改） |
| 服务端 ingress | `icmp_id = X` | 写入 `session_key.sport`；重建 UDP 的源端口 |
| 服务端 ingress | `icmp_seq = P` | 写入 `session_value.client_sport` |
| 服务端 egress | `icmp_id = session.sport (X)` | 回填该会话的 NAT 后 id |
| 服务端 egress | `icmp_seq = session.client_sport (P)` | 回填客户端原始 UDP 源端口 |
| 客户端 ingress | `code = uid` | 查 `ingress_peer_map` |
| 客户端 ingress | `icmp_seq = P` | 重建 UDP 的目的端口（本地应用端口） |

## 4. 边界与约束

- **同一台客户端主机多个 UDP 源端口**：可以共用一个 UID。各流在 `session_map` 中按自己的 `sport` 独立记录，回包严格回填各自的 id，客户端入向再按 `seq` 还原到本地端口。
- **多台客户端设备**：建议按 WireGuard 文档为每台设备分配唯一 UID，因为服务端 `user_map` 每个 UID 只保存一份地址/端口/备注配置。
- **UID 0**：避免使用 UID 0。普通 ICMP Echo Reply 的 `code` 也是 0，UID 0 客户端会把发往服务器的普通 ping 回复误当成隧道回包转成 UDP；请使用 1 ~ 255。
- **NAT 改写 `icmp_id`**：不影响正确性；服务端会话按“看到的 id”记录，回包用同一 id。
- **UDP 源端口 0 / ICMP `seq=0`**：按“未使用/保留”处理，ingress 拒绝 `seq == 0`，`tuctl` 解析端口也拒绝 0。
- **IPv4 UDP checksum=0**：合法（表示未计算校验和），egress 可正常转成 ICMP；IPv6 仍要求非零校验和。
- **IPv4 分片**：非首片原样放行；命中隧道查找的分片因需要改写 L4 头会被丢弃。GSO 报文不支持，会被丢弃。
- **kmod 互通**：server/client 之间的 ICMP 数据面线上格式保持与 `tutuicmptunnel-kmod` 兼容，可分别升级。
