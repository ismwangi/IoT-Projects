# Node-RED dashboard (Stage 3)

A live web dashboard for the tank controller, built with Node-RED and Dashboard 2.0. It subscribes to the controller's MQTT topics and shows the tank, pump, mode and history, and it sends the Stage 2 commands from buttons.

The dashboard runs on your own computer and only works while Node-RED is running. It talks to the same public broker as the Wokwi simulation, so Wokwi and Node-RED can be on different machines.

## What you see

| Group | Contents |
|---|---|
| **Tank** | Tank-shaped gauge showing level % |
| **Controller** | Online/offline status, state, mode, pump, float switch, source, sensor distance, setpoints, last event |
| **Level history** | Line chart of the level with the start and stop thresholds, last hour |
| **Remote control** | Buttons for `auto`, `hold`, `force`, a text box for setpoints (`start,stop`), and a button to restore default setpoints |

Faults and rejected commands also appear as pop-up notifications (red for a fault, orange for a rejected command).

## Setup

### 1. Install Node.js and Node-RED

1. Install the LTS version of Node.js from nodejs.org. On Windows, accept the installer defaults, then close and reopen your terminal.
2. In a normal (not administrator) terminal, install Node-RED:

   ```
   npm install -g node-red
   ```

   On Linux or macOS, put `sudo` in front.
3. Start it:

   ```
   node-red
   ```

   Keep this terminal open. Closing it stops Node-RED.
4. Open <http://localhost:1880> in your browser. This is the Node-RED editor.

### 2. Install the dashboard package

In the editor, open the menu (top right), choose **Manage palette**, open the **Install** tab, search for `@flowfuse/node-red-dashboard` and install it.

Install exactly that package. The older `node-red-dashboard` is a different, deprecated package and will not work with this flow.

### 3. Import the flow

1. Open the menu, choose **Import**, and select `tank-dashboard-flow.json` from the `dashboard/` folder (or paste its contents).
2. Import it as a new flow, then click **Deploy**.
3. Open <http://localhost:1880/dashboard/tank>.

If imported nodes look dashed or red with a question mark, the dashboard package from step 2 is not installed yet.

### 4. Run the simulation

Start the Wokwi simulation (Stage 2 firmware). Within a few seconds the dashboard shows the controller as online and the gauge starts moving as you drag the HC-SR04 distance slider.

## Changing the topic base

The flow uses the topic base `isaacmwangi/tank01`, matching `TOPIC_BASE` in the sketch. If you change it in the sketch, replace it in the flow file as well. It appears in the three `mqtt in` nodes and the two `mqtt out` nodes. A find-and-replace in the JSON file before importing is the quickest way.

## Tests

| # | Test | Expected result |
|---|---|---|
| 1 | Open the dashboard with the simulation running | Controller shows `online`, all readings populate within 5 s |
| 2 | Open the dashboard with the simulation stopped | Last known values still appear from the retained messages, controller shows `offline` once the broker publishes the last-will |
| 3 | Drag the HC-SR04 distance slider | Gauge and chart follow within 5 s, state changes appear at once |
| 4 | Press **Hold (pump off)** | Mode shows `hold`, pump goes OFF, last event shows the mode change |
| 5 | Press **Force fill** at a low level | Mode shows `force`, pump starts after the minimum off time |
| 6 | Press **Force fill** with the float switch set to full | Orange notification: command rejected |
| 7 | Type `30,80` in the setpoints box and press Enter | Setpoints text updates, the thresholds on the chart move |
| 8 | Type `50,55` | Orange notification: command rejected (band too narrow) |
| 9 | Freeze the slider while the pump runs | Red notification: fault, mode returns to `auto` |

## Troubleshooting

- **Dashboard is blank or says nothing is connected:** check that Node-RED is running and that the simulation is running. The Node-RED editor shows a green "connected" badge under each MQTT node when the broker connection works.
- **Controller stays `offline`:** the topic base in the sketch and in the flow do not match, or the simulation has not connected yet.
- **Buttons do nothing:** check the `event` text for a rejection reason, and confirm the `mqtt out` nodes show connected.
- **Port 1880 in use:** another program or an old Node-RED is running. Start Node-RED on another port with `node-red -p 1881`.

## Security

- The broker is public with no authentication. Anyone who knows the topic base could read the telemetry or send the same commands, within the interlock limits described in [`mqtt.md`](mqtt.md).
- The Node-RED editor has no password by default. Run it on your own computer, do not expose port 1880 to a network, and add editor authentication in Node-RED's settings if you ever host it.
