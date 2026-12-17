/**
 * script.js
 *
 * Browser side of the fan controller interface. Receives the values from the
 * ESP32 via the WebSocket gateway (server.js) and updates the bar display,
 * the digit matrix, the RPM value and the status LEDs. The four buttons send
 * commands back to the ESP32.
 */

// Open the WebSocket connection to the Node.js gateway
const socket = new WebSocket("ws://localhost:8080");

socket.onopen = () => {
  console.log("Connected to the server.");
};

// Central object that stores the last update timestamp per value
const lastUpdateTimes = {};
const throttleIntervalMs = 250; // Same interval for all values (250 ms)

// The four buttons
const btnOn = document.querySelector(".control-button--on");
const btnOff = document.querySelector(".control-button--off");
const btnUp = document.querySelector(".control-button--up");
const btnDown = document.querySelector(".control-button--down");

btnOn.addEventListener("click", () => {
  socket.send(JSON.stringify({ type: "command", action: "on" }));
});

btnOff.addEventListener("click", () => {
  socket.send(JSON.stringify({ type: "command", action: "off" }));
});

btnUp.addEventListener("click", () => {
  socket.send(JSON.stringify({ type: "command", action: "up" }));
});

btnDown.addEventListener("click", () => {
  socket.send(JSON.stringify({ type: "command", action: "down" }));
});

// Generic throttling function
function updateThrottled(key, value, applyUpdate) {
  const now = Date.now();
  const lastTime = lastUpdateTimes[key] || 0;

  // Check whether the interval for this specific key has elapsed
  if (now - lastTime < throttleIntervalMs) {
    return; // Too early, discard
  }

  // Update the timestamp
  lastUpdateTimes[key] = now;

  // Run the UI logic that was passed in
  applyUpdate(value);
}

socket.onmessage = (event) => {
  try {
    const data = JSON.parse(event.data);

    console.log("MESSAGE RECEIVED:", data);
    console.log("TYPE:", data.type);
    console.log("VALUE:", data.value);

    // 1. Process bar level
    if (data.type === "barLevel") {
      console.log(">>> BAR LEVEL DETECTED:", data.value);

      updateLeds(data.value);
    }

    // 2. Process segment value (throttled)
    if (data.type === "digit") {
      console.log(">>> DIGIT DETECTED:", data.value);
      updateThrottled("segment", data.value, (value) => {
        showDigitOnMatrix(value);
      });
    }

    // 3. Process RPM value (throttled)
    if (data.type === "currentRpm") {
      updateThrottled("rpm", data.value, (value) => {
        const element = document.getElementById("rpm-value");
        if (element) {
          element.textContent = value;
        }
      });
    }

    // Fan status LED OFF
    if (data.type === "ledFanOff") {
      const element = document.getElementById("symbol-led1");
      if (element) {
        if (data.value == 0) {
          element.classList.remove("active");
        } else {
          element.classList.add("active");
        }
      }
    }

    // Fan status LED ON
    if (data.type === "ledFanOn") {
      const element = document.getElementById("symbol-led2");
      if (element) {
        if (data.value == 0) {
          element.classList.remove("active");
        } else {
          element.classList.add("active");
        }
      }
    }

    // Fan status LED FAULT
    if (data.type === "ledFanFault") {
      const element = document.getElementById("symbol-led3");
      if (element) {
        if (data.value == 0) {
          element.classList.remove("blinking");
        } else {
          element.classList.add("blinking");
        }
      }
    }
  } catch (e) {
    console.error("Error while processing the message:", e);
  }
};

/**
 * Updates LEDs 1 to 4 based on the bar level (0 to 4)
 */
function updateLeds(level) {
  console.log(`Updating fan stage LEDs to bar level: ${level}`);

  for (let i = 1; i <= 4; i++) {
    const ledElement = document.getElementById(`led${i}`);
    if (ledElement) {
      if (i <= level) {
        ledElement.classList.add("active");
      } else {
        ledElement.classList.remove("active");
      }
    }
  }
}

/**
 * Updates the matrix display
 */
function showDigitOnMatrix(digit) {
  const element = document.querySelector(".matrix-display");
  if (!element) return;

  for (let i = 0; i <= 9; i++) {
    element.classList.remove(`n${i}`);
  }

  element.classList.add(`n${digit}`);
}
