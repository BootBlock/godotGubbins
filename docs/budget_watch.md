# What a watch on the budgets costs

`figures` tells for each watch what it costs in this game, such as `13.3 us a frame`. The judge alone may cost no more than 2 us a frame at 60
frames a second. Two runs of commit f3b0f0d had this cost, in a small scene on an Intel graphics card, with a processor that other programs
kept 96 to 100 % busy:

| What | Run 1 | Run 2 |
|---|---|---|
| The judge alone: whether to judge now, the pace of the game, and each figure against its budget | 1.39 us | 1.37 us |
| All that such a watch costs more than a watch on a condition with 14 figures | 1.71 us | 1.43 us |

- Each number is the mean of all frames. The judge works in the four frames a second that have a row, and the others count too.
- The limit is for a run with one timer around the judge and none inside it. A pair of timers costs 0.9 us there, so ten pairs in
  a row would cost as much as the largest part that they measure.
- On Windows, a worker thread asks the system for the refresh rate of the screen, because the answer takes 70 to 170 us. On Linux the main
  thread asks, because the engine shares its connection to the screen with no other thread. It asks no more than once each 1.5 s, and
  only while a watch or a board needs the rate.
