# Breadboard final demo

Use the working checkoff power, CAN and PWM wiring. N2 steers on A1. N3 drives right IN1 from A1 and left IN3 from D5. IN2/IN4 are grounded and both enable caps are installed.

## Feedback wiring

The **two outer motor contacts** stay on their verified H-bridge outputs. Identify the four middle contacts by their motor-side function. Starting beside the manufacturer's motor-minus contact, the order is sensor ground, B, A, sensor supply. The mating cable view can mirror this order.

| Signal | Left motor | Right motor |
|---|---|---|
| Encoder GND | N3 GND | N3 GND |
| Phase B | N3 D8 / PA9 | N3 CN10 pin 12 / PA12 |
| Phase A | N3 D7 / PA8 | N3 CN10 pin 14 / PA11 |
| Encoder power | N3 3V3 | N3 3V3 |

Current inputs use the three 5 A ACS712 modules, 5 V module power, common ground and a separate equal-resistor output divider per module. Wire each OUT through 4.7 kΩ to its ADC junction and another 4.7 kΩ from that junction to ground. Right motor: N3 A2/PA4. Left motor: N3 CN10 pin 24/PB1. Servo: N2 A2/PA4. The nominal ADC midpoint is 1.25 V; measure at zero current and calibrate if necessary. The 0.1 A telemetry is sampled, not peak or RMS current. A disconnected analog input can float. Use --force-port 0 until servo sensing is connected and verified.

## Build and deploy

In the Lab 5 Mac checkout after applying the source patch:

    source ./setup.sh
    west build -b nucleo_f401re/stm32f401xe -d build-final-n2 . -- -DLAB_NODE_ID=2 -DLAB_FINAL_DEMO=ON
    west build -b nucleo_f401re/stm32f401xe -d build-final-n3 . -- -DLAB_NODE_ID=3 -DLAB_FINAL_DEMO=ON

With actuator power off, connect one ST-LINK at a time:

    west flash -d build-final-n2 -r openocd --no-rebuild --verify

Swap to N3:

    west flash -d build-final-n3 -r openocd --no-rebuild --verify

On the Pi update the Lab 5 checkout to the same revision, stop the previous cockpit and run:

    sudo python3 pi/demo/setup_can.py
    mkdir -p captures
    run="captures/final-$(date +%Y%m%d-%H%M%S)"
    sudo pi/.venv/bin/python -u pi/demo/cockpit.py --csv "$run.csv" 2>&1 | tee "$run.log"

The sender still uses UDP 8000. The cockpit returns a signed force byte to the sender's IP on UDP 8001. The included tools/windows-wheel-feedback.patch adds a receiver-side 200 ms timeout to the existing Windows proxy, which otherwise keeps the most recent force applied during Pi loss. Before demonstrating isolation with haptics, copy the patch to the Windows proxy folder, run git apply --check windows-wheel-feedback.patch and git apply windows-wheel-feedback.patch there, then restart the proxy. Preserve the proxy's working IP addresses. To leave force disabled, add --force-port 0 to the cockpit command.

## Bench test

Start with actuator power off and logic and encoder supplies on. Roll each wheel forward briskly and independently while watching the Pi feedback line (2 Hz report, signed speeds in 2 RPM increments). Sustained forward movement should read positive only on the corresponding channel. Swap only the A/B wires of a channel with reversed feedback, with power off. Check all three nominal current offsets at zero load. Raise the rear wheels before applying actuator power. Test low throttle, braking, and the existing zone failure and recovery sequence. 100% throttle requests 120 RPM; physical tuning and the reachable speed depend on the chassis. Missing feedback under sustained drive or reversed feedback can trip N3's local fault; diagnose before recovering it. The Pi displays motor and servo currents and a signed wheel-force command capped at 25%. Verify that it resists steering on both sides. The Pi zeros force on timeout or error; the proxy timeout covers complete Pi or wireless loss.
