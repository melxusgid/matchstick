# M5CYBER NEWS WORLD for the Waveshare ESP32-C6-LCD-1.47

A port of [M5CyberNews-World](https://github.com/LeandroSummo/M5CyberNews-World) by LeandroSummo,
an RSS headline reader and internet clock made for the M5StickC Plus2. The look and the feeds
(BBC, The Guardian, NPR, Sky News) are the original's. The Matchstick library supplies the
screen and turns the board's one button (BOOT) into the Stick's two.

![The menu](../../docs/menu.png)

## Controls

The strip under the picture always says what the button does.

| Screen | Tap | Double tap | Hold |
|--------|-----|------------|------|
| Clock | menu | | |
| Menu | next entry | | select |
| News | next headline | scroll | menu |
| Set timezone | +1 hour | -1 hour | save |
| WiFi setup | | | cancel |

News dims after 12 seconds and goes back to the clock after 30. The first press on a dimmed
screen only brightens it.

**FLIP SCREEN** in the menu turns the picture half way round, so the USB plug can be on either side.
The choice is kept when the board is unplugged.

## WiFi

The board first tries the WiFi details already saved on it. If they do not work, it opens the network
`M5-CYBER`: join it with a phone and choose your WiFi on the page that opens. **WIFI SETUP** in the
menu opens it again. Installing an app with M5Launcher clears the saved WiFi, so you set it up again after that.

The `M5-CYBER` network has no password, so do the setup somewhere you trust.

## Time zone and privacy

Unless you set the time zone by hand, the board asks [ipapi.co](https://ipapi.co) for it once at
every start, over HTTPS. That service sees your internet (IP) address and works out your rough
location from it; the city is shown on the clock and saved on the board. After **SET TZ** it is no
longer asked, but the clock then does not follow daylight saving.

The news sites also see your IP address when a feed is fetched.

## Changes from the original

- Feeds are read piece by piece (`FeedTitles.h`), as this board has too little memory to hold one.
- HTTPS certificates are checked.
- Feeds are fetched when opened and at most every 5 minutes, and you keep your place.
- If a fetch fails, the headlines already loaded stay.
- The return to the clock works; the screen no longer goes to sleep.
- Time zones with half hours work.
- No battery level or jingles: the board has no battery or buzzer.

## Building

Needs the ESP32 Arduino core and the libraries M5GFX and WiFiManager. From the top folder of Matchstick:

```
arduino-cli compile -b esp32:esp32:esp32c6:CDCOnBoot=cdc,PartitionScheme=huge_app --library . examples/M5CyberNewsWorld
```

`test/run.sh` tests the feed reader on a computer.

Over USB serial, the board answers `status` and `shot` (a screenshot), and `tap`, `double` and
`hold` act as the button.

## License

MIT, as the original: see [LICENSE](LICENSE). The news belongs to its publishers.
