const express = require('express');
const WebSocket = require('ws');
const path = require('path');

const app = express();
const port = 3000;

// Replace with your ESP32's IP address
const ESP32_IP = '192.168.1.131'; // Change this to your ESP32's IP
// IMPORTANT: The port below is for the WebSocket server on the ESP32.
// A typical network port for an ESP32 web server is 81.
// It is NOT the COM port you use to flash the board.
const ESP32_WS_PORT = 4; // Change the port to match your ESP32 code.

app.use(express.json());
app.use(express.static(path.join(__dirname, 'public')));

// WebSocket connection to ESP32
let esp32WebSocket = null;
let ledStates = [false, false, false, false];
let ledPins = [13, 12, 14, 27];
let connectionStatus = 'disconnected';

// WebSocket server for browser clients
const wss = new WebSocket.Server({ port: 8080 });

// Connect to ESP32 WebSocket
function connectToESP32() {
    console.log('Attempting to connect to ESP32 WebSocket...');
    
    // Construct the WebSocket URL for the ESP32
    esp32WebSocket = new WebSocket(`ws://${ESP32_IP}:${ESP32_WS_PORT}`);
    
    esp32WebSocket.on('open', () => {
        console.log('Connected to ESP32 WebSocket');
        connectionStatus = 'connected';
        
        esp32WebSocket.send(JSON.stringify({
            command: 'get_status'
        }));
        
        broadcastToBrowsers({
            type: 'connection_status',
            status: 'connected'
        });
    });
    
    esp32WebSocket.on('message', (data) => {
        try {
            const message = JSON.parse(data.toString());
            console.log('Data from ESP32:', message);
            
            if (message.type === 'status_update') {
                ledStates = message.leds;
                ledPins = message.pins;
                
                broadcastToBrowsers({
                    type: 'led_status_update',
                    leds: message.leds,
                    pins: message.pins,
                    states: message.states
                });
            }
        } catch (error) {
            console.error('Error parsing ESP32 message:', error);
        }
    });
    
    esp32WebSocket.on('close', () => {
        console.log('ESP32 WebSocket connection closed');
        connectionStatus = 'disconnected';
        
        broadcastToBrowsers({
            type: 'connection_status',
            status: 'disconnected'
        });
        
        setTimeout(connectToESP32, 3000);
    });
    
    esp32WebSocket.on('error', (error) => {
        console.error('ESP32 WebSocket error:', error.message);
        connectionStatus = 'disconnected';
    });
}

// Browser WebSocket clients management
wss.on('connection', (ws) => {
    console.log('Browser client connected');
    
    ws.send(JSON.stringify({
        type: 'initial_status',
        leds: ledStates,
        pins: ledPins,
        connectionStatus: connectionStatus
    }));
    
    ws.on('message', (data) => {
        try {
            const message = JSON.parse(data.toString());
            console.log('Command from browser:', message);
            
            if (esp32WebSocket && esp32WebSocket.readyState === WebSocket.OPEN) {
                console.log('Sending to ESP32:', message);
                esp32WebSocket.send(JSON.stringify(message));
            } else {
                ws.send(JSON.stringify({
                    type: 'error',
                    message: 'ESP32 not connected'
                }));
            }
        } catch (error) {
            console.error('Error parsing browser message:', error);
        }
    });
    
    ws.on('close', () => {
        console.log('Browser client disconnected');
    });
});

function broadcastToBrowsers(message) {
    wss.clients.forEach((client) => {
        if (client.readyState === WebSocket.OPEN) {
            client.send(JSON.stringify(message));
        }
    });
}

// HTTP Routes for fallback/testing
app.get('/', (req, res) => {
    res.sendFile(path.join(__dirname, 'public', 'index.html'));
});

app.get('/status', (req, res) => {
    res.json({
        leds: ledStates,
        pins: ledPins,
        connectionStatus: connectionStatus,
        esp32IP: ESP32_IP
    });
});

app.post('/control-led', (req, res) => {
    const { led, state } = req.body;
    
    if (esp32WebSocket && esp32WebSocket.readyState === WebSocket.OPEN) {
        esp32WebSocket.send(JSON.stringify({
            command: 'set_led',
            led: parseInt(led),
            state: state === 'on' || state === true
        }));
        
        res.json({ success: true, message: 'Command sent to ESP32' });
    } else {
        res.status(503).json({ error: 'ESP32 not connected' });
    }
});

app.post('/pattern/:name', (req, res) => {
    res.status(404).json({ error: 'Patterns not supported in this version' });
});

// Start servers
app.listen(port, () => {
    console.log('🚀 LED Controller Server started!');
    console.log(`Web Interface: http://localhost:${port}`);
    console.log(`WebSocket: ws://localhost:8080`);
    console.log(`ESP32 Target: ${ESP32_IP}:${ESP32_WS_PORT}`);
});

// Connect to ESP32 on startup
setTimeout(() => {
    connectToESP32();
}, 1000);

// Keep connection alive with heartbeat
setInterval(() => {
    if (esp32WebSocket && esp32WebSocket.readyState === WebSocket.OPEN) {
        esp32WebSocket.send(JSON.stringify({
            command: 'get_status'
        }));
    }
}, 10000); // Every 10 seconds
