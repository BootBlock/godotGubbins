# Long answers: get less, or get the rest

An answer has at most 8,000 characters. The first line counts what there is. If there is more, it ends with `next=`:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> inspect {"view": "tree", "max_chars": 500}
<record>
> inspect {"view": "tree", "cursor": "<next>", "max_chars": 500}
<record>
> session {"action": "stop"}
<record>
```

Give the word after `next=` as `cursor`. The pages come from one copy, so they fit together although the game goes on. The
copy is kept for 60 seconds after you last used it. After that, ask again without `cursor`.

Before you read a second page, try to ask for less:

- `logs`: a `match`, one of the `kinds`, or `after` with the last number that you saw.
- `inspect`, `tree`: a `path` that starts lower, a smaller `depth`, or `find`.
- `inspect`, `node`: the names of the `properties` that you want.

`max_chars` sets the length of one page, from 500 to 40,000. A long page stays in your context, so raise it only when you
will read all of it.
