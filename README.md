# NetWatch • SNMP network monitoring system

**C++17 · Linux · Net-SNMP · UDP · Python test agents**

When a switch stops forwarding traffic, can you tell whether its interface is
down or its management agent has stopped answering? NetWatch checks both.
Three local agents simulate independent faults while the monitor measures
traffic, records changes and confirms recovery.

[Recorded run](docs/demo.txt) · [Protocol and design](docs/guide.md) · [Tests](tests/integration.py)

## Run on Ubuntu or WSL2

Start in the project root. Only package installation needs admin rights.

```bash
sudo apt update
sudo apt install -y build-essential libsnmp-dev snmp python3
make test
make demo
cat logs/events.log
```

The demo starts three Python agents on free loopback UDP ports, runs eight
polls per agent and stops the agents automatically. All traffic stays on the
local machine. No router, cloud service, background SNMP daemon or credentials
are required. The agent data is simulated. The manager sends actual SNMPv2c
GET requests and decodes the responses with Net-SNMP.

## What to watch

| Poll | Observation | Decision |
| --- | --- | --- |
| 1–2 | All agents answer | Establish a baseline, then show rates |
| 3 | Switch-B reports a down link. Access-C misses one reply | Raise a link alarm and wait for another poll on Access-C |
| 4 | Edge-A adds eight input errors. Access-C misses again | Raise two alarms |
| 5 | Edge-A reports no new errors. Other faults persist | Clear one alarm and suppress duplicates |
| 6 | Switch-B and Access-C recover | Clear the remaining two alarms |
| 7–8 | All nodes answer | Resume rates after the missing samples |

The expected summary is **three alarms, three clears and three unsuccessful
polls**. The three missed replies are intentional. Each run appends timestamped
events to `logs/events.log`. Times and rates vary by machine.

## Design

```mermaid
flowchart TD
    C[Node configuration] --> M[C++ poll coordinator]
    M --> W[One asynchronous request per node]
    W <-->|SNMPv2c over UDP| A[Three local agents]
    W --> V[Validate OIDs and types]
    V --> R[Counter deltas and link state]
    R --> F[Per-node alarm state]
    F --> D[Terminal report]
    F --> L[UTC event log]
```

- [client.hpp](src/client.hpp) owns the Net-SNMP sessions and checks each response.
- [model.hpp](src/model.hpp) calculates rates and detects state transitions.
- [main.cpp](src/main.cpp) loads configuration, runs concurrent polls and prints metrics.
- [agents.py](lab/agents.py) implements the small subset of SNMPv2c needed by the lab.

## Manual lab

In terminal A, run `python3 lab/agents.py`. In terminal B, run

```bash
make
./build/netwatch lab/nodes.conf 8 1000 250 2 5
```

| Argument | Meaning | Range |
| --- | --- | --- |
| lab/nodes.conf | One unique name, local UDP port and interface index per row | 1–16 nodes |
| 8 | Poll rounds | 0 for continuous, up to 1,000,000 |
| 1000 | Target interval in milliseconds | 20–60,000 |
| 250 | Per-request timeout in milliseconds | 10–10,000 |
| 2 | Consecutive timeouts before alarm | 1–100 |
| 5 | New input errors per sample before alarm | 1–1,000,000 |

Without arguments the binary runs continuously with the example configuration.
Press Ctrl+C to stop each process. The standalone binary writes `events.log`
in the current directory. Restart the agents to reset the fault sequence.
Every valid GET advances its target's scenario by one request.

## Checks and limitations

`make test` runs C++ unit checks and four integration tests, including a separate
read with the Net-SNMP command-line client. GitHub Actions runs the same checks
on Ubuntu. Use `make clean` to discard compiled binaries.

This is a read-only, loopback-only learning project. It polls one interface
per configured node and supports a fixed set of objects. No traps, discovery,
remote configuration, SNMPv3 or optical hardware are implemented. SNMPv2c
communities are visible in packet captures. Use the disposable lab value only.

## Execution and Results

### 1. Network Monitoring Dashboard

Real-time monitoring of interface status, device uptime,
incoming and outgoing traffic across simulated network nodes.

![Network Dashboard](docs/screenshots/network-dashboard.png)

### 2. Network Fault Detection

Detection of interface failures, input error threshold
violations and device communication timeouts.

![Fault Detection](docs/screenshots/fault-detection.png)

### 3. Automatic Fault Recovery

Automatic identification of restored connectivity
and clearance of active network alarms.

![Fault Recovery](docs/screenshots/fault-recovery.png)

### 4. Alarm and Event History

Timestamped event logs documenting fault detection
and recovery across monitored devices.

![Event Logs](docs/screenshots/event-logs.png)

### 5. SNMP Protocol Analysis

SNMPv2c GET requests and responses captured
and inspected using Wireshark.

![Wireshark Analysis](docs/screenshots/wireshark-analysis.png)

### 6. Automated Testing

Unit and integration tests validating SNMP communication,
traffic calculations and fault management.

![Test Results](docs/screenshots/test-results.png)