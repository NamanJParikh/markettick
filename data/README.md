# data/

ITCH files go here. Everything in this folder except this README is git-ignored.

```sh
# ~3.7 GB download, ~10 GB once decompressed
curl -o data/07302019.NASDAQ_ITCH50.gz \
  "https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/07302019.NASDAQ_ITCH50.gz"
gunzip -k data/07302019.NASDAQ_ITCH50.gz
```

Source listing: <https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH>
