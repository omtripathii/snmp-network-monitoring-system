# Inside one poll

## 1. Read a device

A manager asks an agent for values identified by object identifiers (OIDs).
The manager builds one GET with six variable bindings per device. The numeric
prefix below is 1.3.6.1.2.1. Replace i with the configured interface index.

| Object | Suffix | Meaning |
| --- | --- | --- |
| sysUpTime.0 | 1.3.0 | Hundredths of a second since management initialization |
| ifOperStatus | 2.2.1.8.i | 1 means operationally up, 2 means down |
| ifHCInOctets | 31.1.1.1.6.i | Total bytes received, 64-bit |
| ifHCOutOctets | 31.1.1.1.10.i | Total bytes sent, 64-bit |
| ifInErrors | 2.2.1.14.i | Cumulative inbound packet errors |
| ifCounterDiscontinuityTime | 31.1.1.1.19.i | Uptime when counters last became discontinuous |

The lab agents implement interface 1. A different index returns an exception
value and the client prints BAD_DATA. An SNMP error response is tracked
separately from a timeout. A timeout alone cannot identify the root cause.

## 2. Interpret the counters

Suppose the receive counter increases by 1,250,000 bytes over one second.
Multiply the difference by eight, divide by measured seconds, then divide
by 1,000,000. The result is 10 Mbps. The calculation uses a monotonic clock
so it does not depend on the configured polling interval.

The client prints a dash until two comparable samples exist. After a missing
reply, decreasing counter, uptime rollback or discontinuity, it starts a new
baseline. It deliberately skips ambiguous wraparound samples. ERRORS+ is
a per-sample increment, so changing the interval changes threshold sensitivity.

## 3. Decide when to raise an alarm

```mermaid
stateDiagram-v2
    [*] --> Healthy: Valid response
    Healthy --> Retry: First timeout
    Retry --> Healthy: Valid response
    Retry --> NoResponse: Second timeout
    NoResponse --> NoResponse: Further timeouts
    NoResponse --> Healthy: Valid response
```

The diagram shows reachability with the default threshold. Link and error
alarms are independent. A valid response can clear NO_RESPONSE while still
reporting a link fault. Only transitions appear in the log. The terminal
shows the highest-priority state. An alarm clears only with supporting data.

## 4. Understand concurrency

Net-SNMP is initialized before workers start. Each node has its own
single-session API handle. Each round launches one asynchronous poll per
node. The main thread collects futures in configuration order and owns all
mutable alarm state and file output. There are no shared worker writes to the
dashboard. A slow reply can delay the next round. Rounds never overlap.
The 16-node bound keeps this simple model suitable for a laptop.

## 5. Inspect a packet

Start the manual agents and run the command below separately from the demo.

```bash
snmpget -v2c -c netwatch-lab -On 127.0.0.1:11611 \
  .1.3.6.1.2.1.1.3.0 .1.3.6.1.2.1.2.2.1.8.1
```

For Wireshark, capture on the Linux loopback interface in the same network
namespace as the agents. Use the capture filter
`udp portrange 11611-11613`. In WSL2, the Windows host adapter may not
see Linux loopback traffic. If needed, use tcpdump inside WSL first.

```bash
sudo apt install -y tcpdump
sudo tcpdump -i lo -w lab.pcap 'udp portrange 11611-11613'
```

Run the manual client in another terminal, stop the capture with Ctrl+C,
then open the file in Wireshark. Use **Analyze → Decode As → SNMP** for a
nonstandard port if needed. Match request IDs on a GET and its response.
Check the interface value for Switch-B. Find three unanswered GETs to
Access-C. Keep the capture private because it includes the lab community.

## 6. Practice explaining the design

- Why use two missed polls? A single dropped UDP datagram can be transient.
  A higher threshold reduces false alarms but delays detection.
- Why use 64-bit counters? A busy interface can wrap a 32-bit byte counter
  between samples. The first simulated RX reading already exceeds 32 bits.
- How would you scale this? Replace per-round thread creation with a bounded
  worker pool or asynchronous event loop. Measure latency before changing it.
- What does this demonstrate for transport equipment? Management-plane
  polling, counter interpretation and fault reporting. The lab implements
  no OTN framing, optical transmission or hardware interaction.

## Further reading

[SNMP operations, RFC 3416](https://www.rfc-editor.org/rfc/rfc3416)
· [Interfaces MIB, RFC 2863](https://www.rfc-editor.org/rfc/rfc2863)
· [SNMPv2 MIB, RFC 3418](https://www.rfc-editor.org/rfc/rfc3418)
