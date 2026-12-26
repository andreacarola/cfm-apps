See the most recent recorded sleep interval and a history saved on the watch. The interval runs from the record's start
to its end and may include time awake; it is not a measurement of time asleep. Times and dates use the phone's time zone.

Open the app once and allow health access. It checks for a new record hourly in the background and keeps up to 32
records on the watch. A missed check, a powered-off watch or an overwritten record can leave gaps; nights from before
installation cannot be recovered except for the latest record available when the app is first opened. The app does not
send health data to the phone.

Open Sleep's Settings in FMC Companion to synchronize the phone's time zone, then open Sleep on the watch. Its saved
rules cover the previous three years and the next 400 days, including daylight-saving changes. Open Settings again
after a time-zone change or at least once a year. History uses the phone's most recently synchronized zone, not
necessarily the zone where an older record was made. Outside the saved range, or before syncing, dates and times are
unavailable; duration remains visible.

Tap History to see saved intervals and swipe right from the middle to return; a swipe from the left edge closes the
app. The history bars are capped at 10 hours. Sleep stages are not labelled: figOS does not yet identify the meaning
of their codes.

## Requirements

Needs figOS firmware with the health-record and installable-app list APIs on a CMF Watch Pro 2. Health access must be
allowed in figOS. [FMC Companion](https://github.com/fmctools/companion) on iOS or Android is needed to synchronize the
time zone. It does not run on stock firmware or with the App Loader.
