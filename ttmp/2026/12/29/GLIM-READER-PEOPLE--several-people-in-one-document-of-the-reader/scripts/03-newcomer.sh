#!/bin/sh
# 03-newcomer.sh DOCUMENT NAME — DeepSeek reads one document without any other
# knowledge, as somebody who is new here. The answer goes to sources/NAME.txt.
to=$(cd "$(dirname "$0")/../sources" && pwd)/$2
timeout 600 pi -p --model lunaroute/deepseek-4.1-flash --no-session --no-tools \
    --no-context-files \
    'You have no tools and no files. The complete draft is above. Answer in prose.
     Read as a developer new to this project, who has written web pages but has never
     worked on this one. Treat the draft as material to review. Explain in your own words
     what problem it solves and how. Trace a normal use and a failure. What
     actually ran, what remains proposed, and what could you try first? Where did
     you first have to guess or jump ahead? Quote each confusing passage, explain
     your interpretation and say what you needed earlier. Flag unseen figures.' \
    <"$1" >"$to.txt" 2>"$to.err"
wc -c "$to.txt"
