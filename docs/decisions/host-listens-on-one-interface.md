# The Orbital host listens on one network interface

`orbital_host` listens only on the IPv4 address of the network interface named with `--interface`, and shows only that
address, as a QR code and as text below it.

## Why

- **The QR code holds only one address.** The players join by scanning it, so the host listens where the code points.

## Consequences

- The host does not start without `--interface`: without a valid name it lists the interfaces it can listen on and ends.
- Of several IPv4 addresses of one interface, it takes the first.
- Phones on another network of the machine cannot reach it. A loopback interface (`lo0` or `lo`) plays on this machine
  only.

## Rejected

- Listening on every address of the machine (`0.0.0.0`), as the host did before.
