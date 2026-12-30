# Install Stjerna FM on your FM-1

You need a computer with **Chrome or Edge** and a **USB data cable** plugged straight into the computer (no hub).

## 1. Download the build

1. Sign in to GitHub and open the repository's [Actions tab](https://github.com/thsim42/stjerna-fm/actions/workflows/build.yml).
2. Click the newest **build** run with a green tick.
3. Scroll down to **Artifacts** and click **stjerna-fm-xxxxxxx** (the code is the commit). Builds are kept for 30 days.
4. Unzip the download. In it is `install-stjerna-fm-xxxxxxx.html`: the installer, with the firmware inside it.

## 2. Install

1. Back up anything you want to keep on the FM-1, with the firmware you are on now.
2. Connect the FM-1 by USB and switch it on.
3. Double-click `install-stjerna-fm-xxxxxxx.html`. If it doesn't open in Chrome or Edge, drag it onto a Chrome or Edge window.
4. Click **Install** and allow MIDI when the browser asks.
5. The star fills with colour while the number counts to 100%, in about a minute. Don't unplug before that. The FM-1 restarts by itself and shows the star.

## If something goes wrong

- **The install was cut off.** Plug the cable back in, open the page again and press Install. It finishes the job.
- **The browser won't give MIDI access to the page.** Use the command line instead (needs Python 3): `pip3 install mido python-rtmidi`, then `python3 tools/fm1_install.py stjerna-fm-xxxxxxx.fwsc`.
- **Back to another firmware.** Install it with its own installer, as usual.
- **Back to M-VAVE's own firmware.** At the bottom of the installer page, open *Return to official firmware (V15 / V16)* and pick M-VAVE's `FM-1.fwsc` file.
- **The FM-1 doesn't start at all.** Use M-VAVE's M-Flasher or [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) to write a firmware back.

## A permanent install link, later

When this repository is public, the newest build of `main` can also be a web page at <https://thsim42.github.io/stjerna-fm/>. Turn it on under **Settings > Pages > Source: GitHub Actions**, then run the build once more. While the repository is private, that part of the build is skipped.
