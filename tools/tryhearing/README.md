Measures how soon and how well commands are heard, without a microphone and much faster than somebody talks. It feeds recordings to `app/platform/ear`, the part of the app that listens to one sentence.

```shell
scripts/build-tinyasr.sh
blood build dictation.ear --emit staticlib -o /tmp/libear.a
clang -O2 -std=c23 -D_GNU_SOURCE -Iapp/vendor/include -Iapp/platform/native tools/tryhearing/try.c /tmp/libear.a -o /tmp/tryhearing -Lapp/vendor/lib/linux -ltinyasr -lm -lpthread -ldl
/tmp/tryhearing en-ru-uk.tzf app/assets/speech en list.tsv
```

`list.tsv` has a recording (WAV, 16 kHz, one channel, 16 bits) and what is said in it on each line, with a tab between them. A fifth argument is the list of short words that count as commands, one per line (`control.words.few`).

It prints the recording, what is said in it, what was heard, and then in milliseconds after the end of the voice: when the voice was noticed, when the words stood still first and last, when the sentence was over, and when its text was there. Before the end of the voice they are negative.

Three variables change what it does. `NOISE` adds that much hiss, `THREADS` is how many threads the speech model gets (one without it), and with `WHOLE` every sentence counts as complete once its words stand still, as `control.state.State.whole` says of known commands.

`live.c` is built the same way and listens while somebody speaks, to sound on stdin, and says every change of the words at once. `harness/bench/talk` uses it.
