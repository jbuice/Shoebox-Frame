# Runs on the test frame that ended early

They are no evidence for version 1.5.0. They are here so that nobody has to take our word for it that they failed because of the test. The run that counts is `../device-page.txt`.

| Log | Where it ended | Why |
|---|---|---|
| `device-page-1.txt` | "three photos sent" without the page having said so; then 9 photos on the frame, where the test waited for 10 | The test (`web/test/browser/device.mjs`) waited until three marks for "well" were on the page. "On the screen now", the mark of the owner's photo that was being shown, was one of them. So it opened the page anew while its third photo was on its way. Put right in `3b1506e` |
| `device-page-2.txt` | "photo 1 read back from the frame is the preview": no | The page reads one picture after the other, 0.2 seconds each, and the owner's seven come first. The test had waited 1.5 seconds, which was enough as long as the frame had no other photos. Put right in `f13121c` |

Both times the test put everything back at its end, and compared the owner's seven photos (every byte), their order, the settings and the time zone.

The first one has also shown something that nobody had planned: the page was closed in the middle of an upload and opened again at once, on the real frame. The next page found the frame at once, with the two photos that had arrived, and the third one was simply not there.
