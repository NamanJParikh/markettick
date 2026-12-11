# data/

ITCH files go here. Everything in this folder except this README is git-ignored.

```sh
# ~3.7 GB download, ~10 GB once decompressed
curl -o data/07302019.NASDAQ_ITCH50.gz \
  "https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/07302019.NASDAQ_ITCH50.gz"
gunzip -k data/07302019.NASDAQ_ITCH50.gz
```

Then cut a small window to work with (whole day replays at speed 1 take 16 hours). This uses the
`release` build (`cmake --preset release && cmake --build --preset release`):

```sh
build/release/itch-tool slice data/07302019.NASDAQ_ITCH50 data/open5m.itch --start 09:30 --end 09:35
```

Source listing: <https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH>
