See the most recent automatically detected sleep interval, a history saved on the watch, and the available stage totals.
The interval runs from the record's start to its end and may include time awake; it is not a measurement of time asleep.
Sleep records and stage totals come from the watch's figOS Health service. Synchronize the watch through Nothing X;
Sleep reads the record already available on the watch and does not request sleep data from FMC Companion or send it to
the phone.

Open the app once and allow health access. It checks for a new record hourly and keeps up to 32 intervals on the watch.
After the first fetch, a newly discovered record can trigger a local notification once it has been saved. A missed
check, a powered-off watch or an overwritten record can leave gaps; nights from before installation cannot be recovered
except for the latest record available when the app is first opened. The app does not send health data to the phone.

The Stages screen shows totals for the API's raw stage codes only. figOS does not define what those codes mean, so
they are not labelled Deep, Light, REM or Awake. Stage details are not kept in the history.

FMC Companion is optional and is used only to synchronize time-zone rules for local date and time display. Open
Sleep's Settings in FMC Companion to sync the phone's zone; its saved rules cover the previous three years and the
next 400 days, including daylight-saving changes. Open Settings again after a time-zone change or at least once a
year. History uses the most recently synchronized phone zone, not necessarily the zone where an older record was
made. Without those rules, local dates and times are unavailable; duration and stage totals remain visible.

Tap History to see saved intervals, then Stages to see the raw stage totals. Swipe right from Stages to return to
History, and from History to return home; a swipe from the left edge closes the app. The history bars are capped at
10 hours.

The app does not show a sleep score or a list of awakenings: neither is provided by the installable-app health API.

## Requirements

Needs figOS firmware with the health-record, installable-app and notification APIs (figOS of 2026-12-22 or later) on
a CMF Watch Pro 2, and Health access must be allowed in figOS. Use Nothing X for the watch's sleep-data
synchronization. [FMC Companion](https://github.com/fmctools/companion) on iOS or Android is optional and only needed
for localized date/time display. Sleep does not run on stock firmware or with the App Loader.
