# Writing the map card

You need `dist/nomad-us-map.img` (31.5 GB), a microSD card and a card reader. Use a **64 GB card marked A1**; a larger one works too. The image needs 31,459,176,448 bytes. A real 32 GB card holds 31 to 32 billion, so some are just large enough and others are not. If yours is too small, Etcher says so before it writes. Very cheap cards sometimes hold less than they claim; the check after writing finds that.

**Writing erases everything on the card.**

**When it is done, your computer will say the card is unreadable and offer to format it. Always answer no (Cancel, Eject or Ignore).** The card has NOMAD's own format. Nothing is wrong with it.

## 1. Check the file

Compare the result with the line in `dist/SHA256SUMS`. They must be the same.

| | In a terminal, in the `dist` folder |
|---|---|
| Linux | `sha256sum -c SHA256SUMS` |
| Mac | `shasum -a 256 -c SHA256SUMS` |
| Windows (PowerShell) | `Get-FileHash nomad-us-map.img -Algorithm SHA256` |

## 2. Write the card with balenaEtcher

This is the same on Windows, Mac and Linux. Etcher is free: https://etcher.balena.io

1. Unplug other USB drives, so you cannot pick the wrong one.
2. Put the card in the reader and start Etcher.
3. **Flash from file**: choose `nomad-us-map.img`. If Etcher says there is no partition table or that the image looks unusual, continue.
4. **Select target**: choose the card. Check that the size is the size of your card. If you are not sure, take the card out and see which entry disappears.
5. **Flash!** Etcher writes the card, then reads it back to check it. Let it finish both.
6. If your computer offers to format or initialize the card, **answer no**.
7. Take the card out, switch NOMAD off and put the card in.

## Without Etcher (Linux)

1. Run `lsblk -o NAME,SIZE,MODEL,TRAN,MOUNTPOINTS` without the card, then again with it. The new line is the card, for example `sdX`. Its size must fit.
2. Unmount it if it shows a mount point: `sudo umount /dev/sdX1`
3. Replace `sdX` with your card. The wrong name erases that disk:

       sudo dd if=dist/nomad-us-map.img of=/dev/sdX bs=4M status=progress conv=fsync

4. Read it back. It must end with "The card is right":

       sudo cmp -n "$(stat -c %s dist/nomad-us-map.img)" dist/nomad-us-map.img /dev/sdX && echo "The card is right"

## Is it right?

On NOMAD, the map shows roads and names, and **Where to?** finds your town. If NOMAD says **No map on the card**, switch NOMAD off, take the card out and put it in again. If that does not help, write the card once more, and then try another card.

NOMAD only ever reads this card. Your settings and messages are not on it.

## A newer map

`card-tools/build_us_card.sh all` makes the image from today's data. It needs about 170 GB of free disk and 9 GB of free memory, and downloads about 43 GB. Run it again after an interruption and it continues.
