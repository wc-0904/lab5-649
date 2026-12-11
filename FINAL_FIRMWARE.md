# Team 10 final demo firmware

Apply final-firmware.patch to the Lab 5 checkout with the working Raft dashboard (base d28643c). Update N2, N3 and the Pi together. Keep the existing Windows wheel proxy and IP settings.

## Load

From the Mac Lab 5 checkout, assuming the bundle was extracted into ~/Downloads/final-firmware:

    git status --short
    git apply --check ~/Downloads/final-firmware/final-firmware.patch
    git apply --index ~/Downloads/final-firmware/final-firmware.patch
    git commit -m "Add final vehicle fault handling and coordinated recovery"
    git push
    source ./setup.sh
    west build -b nucleo_f401re/stm32f401xe -d build-final-n2 . -- -DLAB_NODE_ID=2 -DLAB_FINAL_DEMO=ON
    west build -b nucleo_f401re/stm32f401xe -d build-final-n3 . -- -DLAB_NODE_ID=3 -DLAB_FINAL_DEMO=ON

Turn actuator power off and attach only the steering board's ST-LINK. Flash N2:

    west flash -d build-final-n2 -r openocd --no-rebuild --verify

Swap USB to the drivetrain board. Flash N3:

    west flash -d build-final-n3 -r openocd --no-rebuild --verify

The bundle also includes matching HEX images. As an alternative to west, copy n2-steering.hex to N2's mounted NUCLEO drive, wait for programming to finish, then copy n3-drivetrain.hex to N3's drive.

On the Pi, stop the old cockpit with Ctrl-C. In the Lab 5 checkout on the same branch:

    git pull --ff-only
    sudo python3 pi/demo/setup_can.py
    mkdir -p captures
    run="captures/final-$(date +%Y%m%d-%H%M%S)"
    sudo pi/.venv/bin/python -u pi/demo/cockpit.py --demo-status --csv "$run.csv" 2>&1 | tee "$run.log" | python3 -u pi/demo/demo_display.py

Run the Windows wheel sender. Wait for Pi OK before testing.

## Test an invalid wheel packet

Release throttle, raise the rear wheels and leave the cockpit running. In a second Pi terminal, in Lab 5:

    python3 tools/send_bad_wheel.py --field throttle --side high

The script sends exactly one 276-byte wheel packet to localhost UDP port 8000. Its throttle field is +32768. The cockpit prints the rejected field and value, shows Pi ERROR, discards the pending command and ignores ordinary wheel input for recovery. N3 inhibits PWM and the lamp nodes switch to hazards. Two new presses of wheel test button 3, separated by a release and 50–500 ms, clear the Pi latch. Keep sending valid wheel data. The three zones must become ready and reach the elected leader's recovery epoch before drive resumes.

Use --field steer, throttle, or brake and --side high or low. High sends +32768 and low sends -32769. Recover and wait for OK between cases. To send from a different computer, put the Pi IPv4 address immediately after the script name. Sequence is an unsigned wrapping counter, and button inputs are bit flags.

## Behavior and bench values

* The shared PI controller uses the average encoder velocity and trims the PWM separately for each wheel. With nonzero throttle, 200 ms with no quadrature transition on one wheel starts its duty ramp (nominally 0.5 full scale/s, capped at 100%). A new transition cancels the ramp. Braking and faults override it. A sustained 1.5 s stall still cuts drive.
* Each motor trips on sampled current magnitude of at least 2.0 A for 100 ms. Open load is suspected at no more than 0.1 A for 300 ms with duty at least 50%, target at least 5 RPM and measured speed below 2 RPM in magnitude. An invalid ADC reading for 100 ms under drive also trips. Either side stops both motors. Release throttle and hold brake with both measured currents within ±0.2 A for 500 ms to clear a current fault. Normal operation also requires cluster recovery. Reverse-motion and sustained-stall failures use N3's two-press restore after correcting the fault.
* The trip thresholds are starting values for the 5 A ACS712s with the existing dividers. Check the zero-current readings and normal operating currents on your hardware. Sampled current cannot establish the peak between samples.
* N2 tracks fresh steering when another zone fails, and holds its last pulse on local failure or loss of cockpit commands. The three-wire servo provides no shaft-angle reading. Wheel force still estimates load from current, with the existing 25% cap.
* A deliberate test failure silences CAN transmission. Pi transmission is also inhibited after 100 ms without valid wheel updates. In final-demo builds fault hazards run at 2 Hz, including cockpit loss. The standard Lab 5 build retains the 4 Hz cockpit-loss pattern.
* Normal turn signals start on the illuminated half-cycle. Error clears the selection. Recovery uses heartbeat READY bit 2 and a repeated leader plan (CAN IDs 0x059–0x05B, little-endian term and 32-bit global millisecond epoch). The leader schedules recovery 80 ms ahead. Each receiver rechecks readiness and leader identity. Local health checks determine when each node observes the epoch.
* Both STM32 targets were built and the host suite and simulated drivetrain scenarios were exercised. Physical behavior, current calibration and end-to-end timing require the actual vehicle.
