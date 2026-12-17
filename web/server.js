/**
 * server.js
 *
 * Gateway between the browser (script.js) and the ESP32 (GatewaySerial.cpp).
 * Serves the web interface, forwards JSON lines from the serial port to the
 * browsers via WebSocket, and passes browser commands on to the ESP32.
 */

const express = require("express");
const path = require("path");
const { SerialPort } = require("serialport");
const { ReadlineParser } = require("@serialport/parser-readline");
const { WebSocketServer, WebSocket } = require("ws");

const app = express();
app.use(express.static(path.join(__dirname, "public")));
app.listen(3000, () => {
  console.log("Web interface available at http://localhost:3000");
});

// Create the WebSocket server first
const wss = new WebSocketServer({ port: 8080 });
console.log("WebSocket server running on ws://localhost:8080");

let port = null; // Serial port, null until the ESP is found

function handleSerialLine(line) {
  const cleanLine = line.trim();
  if (!cleanLine) return;
  try {
    const data = JSON.parse(cleanLine);
    wss.clients.forEach((client) => {
      if (client.readyState === WebSocket.OPEN) {
        client.send(JSON.stringify(data));
      }
    });
  } catch (err) {
    // Debug line from the ESP, not JSON: ignore
  }
}

async function connectToEsp() {
  const ports = await SerialPort.list();
  console.log(
    "Ports found:",
    ports.map((p) => `${p.path} (VID ${p.vendorId}, PID ${p.productId})`).join(", ") || "none"
  );

  // Optionally set the port explicitly: $env:COM_PORT="COM6"; node web/server.js
  // 0x303A = Espressif USB vendor ID
  const foundPort = ports.find((p) => p.vendorId && p.vendorId.toUpperCase() === "303A");
  const portPath = process.env.COM_PORT || (foundPort && foundPort.path);

  if (!portPath) {
    console.log("No ESP found, retrying in 3 s");
    setTimeout(connectToEsp, 3000);
    return;
  }

  port = new SerialPort({ path: portPath, baudRate: 115200 });
  port.on("open", () => console.log("Serial connection open:", portPath));
  port.on("error", (err) => console.error("Serial port error:", err.message));
  port.on("close", () => {
    console.log("Port closed, retrying in 3 s");
    setTimeout(connectToEsp, 3000);
  });

  const parser = port.pipe(new ReadlineParser({ delimiter: "\n" }));
  parser.on("data", handleSerialLine);
}

// Forward commands from the browser to the ESP32
wss.on("connection", (ws) => {
  console.log("Browser connected.");

  ws.on("message", (message) => {
    const cleanMessage = message.toString().trim();
    console.log("Received from browser:", cleanMessage);
    if (port && port.isOpen) {
      port.write(cleanMessage + "\n");
    } else {
      console.log("Port not open, command discarded");
    }
  });

  ws.on("close", () => console.log("Browser disconnected."));
});

connectToEsp();