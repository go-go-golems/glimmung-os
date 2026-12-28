"""Which requests may cross a receiver change? Run with Python 3."""
# One accepted request. The effect, unlike a local variable, survives
# the receiver. Try every gap between the events the client cares about.
steps = ("take", "effect", "reply")


def run(prefix, retry):
    count = 0
    queue = True
    answered = False
    for step in prefix:
        if step == "take":
            queue = False
        if step == "effect":
            count += 1
        if step == "reply":
            answered = True
    # Old receiver ends. Only the queue and the external count survive,
    # along with any reply the kernel already accepted.
    if not answered and (queue or retry):
        count += 1
        answered = True
    return count, "answered" if answered else "unknown"


safe, duplicate = [], []
for i in range(len(steps) + 1):
    prefix = steps[:i]
    keep = run(prefix, False)
    replay = run(prefix, True)
    print("after", prefix[-1] if prefix else "enqueue",
          "| keep queued only", *keep, "| retry unanswered", *replay)
    safe.append(keep)
    if replay[0] > 1:
        duplicate.append(prefix[-1])
assert safe == [(1, "answered"), (0, "unknown"), (1, "unknown"),
                (1, "answered")]
assert duplicate == ["effect"]
