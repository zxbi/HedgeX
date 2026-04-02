from tardis_dev import get_exchange_details
details = get_exchange_details("okex-options")
print([dt["id"] for dt in details["datasets"]])
