import asyncio
from tardis_dev import download_datasets

def download():
    download_datasets(
        exchange="deribit",
        data_types=["trades"],
        from_date="2025-06-01",
        to_date="2025-06-02",
        dir="./tardis_data",
        symbols=["BTC-PERPETUAL"]
    )
    print("Done")

if __name__ == "__main__":
    download()
