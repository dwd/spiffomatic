##### Why, this service is automatic
#### it's systematic
## it's
# * * Spiffomatic * *

Spiffomatic is a RESTish API onto Spiffing, designed to allow other services to outsource XMLSPIF, SDN.801(c) and similar to an external implementation.

If we were *those* kinds of people, we'd call it a pre-packaged microservice.

## Build and Distribution

The GitHub build generates a docker image, at docker.cridland.io/spiffomatic

## Running

Spiffomatic starts up and loads all XMLSPIF format SPIFs from the `/etc/spifs` volume. It'll listen on port 8000 (HTTP/1.1, no TLS), expose this as you will. I don't recommend making it public, though in principle it'll do no harm.

Then you can:

### List policies

You can list the policies, primarily to check they've loaded OK:
```shell
curl -v http://localhost:8000/spiffing/policies
```

This gives you a JSON listing of them, with their OIDs and names:
```json
{
  "policies": [
    {
      "name": "NATO",
      "policy_id": "1.3.26.1.3.1"
    }
  ]
}
```

### Label verification

Verify a label by POSTing the raw label in ESS or STANAG 4774 formats:
```shell
curl -v http://localhost:8000/spiffing/label/verify -d '@../spiffing/test-data/nato-4774-17-1.nato'
```

This will respond with a JSON blob containing some info about the label - if it's valid according to the policy:
```json
{
  "display_marking": "NATO UNCLASSIFIED Releasable to ISAF, KFOR, RESOLUTE SUPPORT",
  "policy_id": "1.3.26.1.3.1",
  "policy_name": "NATO"
}
```

### ACDF

Spiffomatic handles multi-policy ACDF, so you pass it a single label and whatever clearances the user holds. Sensibly, this is at most one per policy - Spiffomatic will ignore multiple clearances for the same policy.

If a clearance exists for the label's "native" policy, it will be checked only against this clearance. Otherwise, it'll work through in order trying to find a policy it can convert the label to.

The idea here is that if a user has (for example) both a UK and NATO clearance, then in principle they should have received training in both policies, and will understand the label (and display marking) best in the label's native policy; but if they only have a UK clearance and the label is NATO, then it's better to trtanslate the label into the UK poliocy first. This translation is handled by the SDN.801(c) "encrypt" function.

```shell
curl -v http://localhost:8000/spiffing/acdf -d '{"label":"label-here", "clearances": [ "clearance-1-here", "clearance-2-here"]}'
```

This responds with an ACDF result, and display marking (as from verify above), but in the evaluated clearance's local policy, and a copy of the translated label (which might just be the original).
```json
{
  "display_marking": "NATO UNCLASSIFIED Releasable to ISAF, KFOR, RESOLUTE SUPPORT",
  "policy_id": "1.3.26.1.3.1",
  "policy_name": "NATO",
  "label": "label-here"
}
```

Currently, it'll always output the label in NATO (STANAG 4774) support.

## Formats

Spiffomatic supports only what Spiffing does:

ESS - the BER-encoded, binary format. SDN.801(c) classic, if you like. It writes these in DER, and parses them as BER. Because these are binary, we can't directly use them in JSON - I should definitely do a base64 encoding/decoding wrapper.

XML - the "Spiffy" format used by Spiffing as a simple text XML format.

NATO - STANAG 4774. Note that support extends only as far as is needed to handle ACDF decisions, and neither Spiffing nor Spiffomatic support cryptographic binding, partly because I think it's a bit silly.
