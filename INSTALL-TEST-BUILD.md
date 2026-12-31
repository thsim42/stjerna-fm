# Install Stjerna FM on your FM-1

You need a computer with **Chrome or Edge** and a **USB data cable** plugged straight into the computer (no hub).

1. Back up anything you want to keep on the FM-1, with the firmware you are on now.
2. Connect the FM-1 by USB and switch it on.
3. Open **<https://thsim42.github.io/stjerna-fm/>** in Chrome or Edge. It always has the newest version.
4. Click **Install** and allow MIDI when the browser asks.
5. The star fills with colour while the number counts to 100%, in a minute or two. Keep the page in front, and don't unplug before that. The FM-1 restarts by itself and shows the star.

## If something goes wrong

- **No FM-1 found.** Is it switched on? Use a cable that carries data, plug it straight into the computer and close other music programs. Still nothing? Try another USB socket. Then restart the computer and try again.
- **"Which one is your FM-1?"** Your computer gives the FM-1 another name than most do. Click the one that is your FM-1. Not sure? Unplug it and see which name goes away, then plug it in again. Nothing is sent to a device before you click it.
- **The number stands still.** It shows what the FM-1 really does. After 20 seconds without a sign from it the page offers **Try again**. If that doesn't help, unplug the FM-1, plug it in again and press **Try again**.
- **To report it:** open *Technical log* at the bottom of the page, press **Copy log** and paste it into your message.
- **The install was cut off.** Plug the cable back in, open the page again and press Install. It finishes the job.
- **The browser won't give MIDI access to the page.** Use the command line instead (needs Python 3): `pip3 install mido python-rtmidi`, then `python3 tools/fm1_install.py stjerna-fm-latest.fwsc` with [the newest firmware file](https://thsim42.github.io/stjerna-fm/stjerna-fm-latest.fwsc).
- **Back to another firmware.** Install it with its own installer, as usual.
- **Back to M-VAVE's own firmware.** At the bottom of the installer page, open *Return to official firmware (V15 / V16)* and pick M-VAVE's `FM-1.fwsc` file.
- **The FM-1 doesn't start at all.** Use M-VAVE's M-Flasher or [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) to write a firmware back.

## Try a build before it is released

Every change is also built as a file of its own, before it reaches the page above.

1. Sign in to GitHub and open the repository's [Actions tab](https://github.com/thsim42/stjerna-fm/actions/workflows/build.yml).
2. Click the **build** run you want, with a green tick.
3. Scroll down to **Artifacts** and click **stjerna-fm-0.5-xxxxxxx** (the version, then the code of the build). Builds are kept for 30 days.
4. Unzip the download and double-click `install-stjerna-fm-0.5-xxxxxxx.html`: the same installer, with that build inside it. If it doesn't open in Chrome or Edge, drag it onto a Chrome or Edge window.
