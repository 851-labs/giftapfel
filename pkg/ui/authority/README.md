# ui.authority

Decides whether a control that an input hit may still act: it was on the screen, it is enabled, and it is the same one as when the press began. No C, no clock, no side effects.

- `contract.blood`: the types
- `authority.blood`: the owners of controls and the requests in flight
- `picking.blood`: which region a point is in

Test it with `./b test pkg/ui/authority`.
