# IBM CPW and RAMP-C ratings

Add an **IBM Ratings** screen to BENCH400 and make the same lookup available from the command line. Users can identify the IBM-published performance rating for their AS/400 configuration and see where IBM documented it.

## Ratings to display

- **Commercial Processing Workload (CPW)** is IBM's relative throughput rating for a concurrent database workload. Where IBM lists processor or client/server CPW and interactive CPW, show each with its documented label. [IBM V4R5 Performance Capabilities Reference](https://public.dhe.ibm.com/as400/web/benchmark/AS400_Performance_Capabilities_Reference_V4R5.PDF#page=330)
- **RAMP-C** is IBM's earlier performance ratio. The handbook assigns the 9404 Model B10 a baseline of 1.0 and describes the listed ratios at 70% system utilization on maximum configurations. Store the published ratio independently of CPW. [IBM AS/400e System Handbook rating notes](https://public.dhe.ibm.com/as400/web/handbook/pdf/5486mst.pdf#page=642)

## Lookup behavior

Read the machine type, model, and processor feature where OS/400 exposes them. Use the interactive feature and release when the IBM table distinguishes configurations by those values. If the machine identifies only a model and several records match, present the matching configurations and let the user choose.

Keep the ratings in a versioned reference table. Each entry should carry the hardware configuration, applicable OS/400 release when specified, published rating or availability status, and the IBM document edition and page. Display **N/A** where IBM uses that label, preserve published zeroes, and say **No matching rating** when the catalog has no entry.

The handbook gives these examples for the 9401 series. [IBM AS/400e System Handbook, PDF page 616](https://public.dhe.ibm.com/as400/web/handbook/pdf/5486mst.pdf#page=616)

| Model | Published CPW | Published RAMP-C ratio |
|---|---:|---:|
| 9401 P01 | N/A | 2.5 |
| 9401 P02 | 7.3 | 2.5 |

## Future benchmark

A **Commercial Workload** benchmark could run concurrent DB2 jobs against a test database and report committed new orders per minute and response-time percentiles. Use its measured throughput to calculate a BENCH400 ratio against a saved run of the same workload. Label that result **BENCH400 relative throughput**. Reproducing an IBM rating would require IBM's original workload, reference results, and measurement procedure. [IBM V4R5 CPW benchmark specification](https://public.dhe.ibm.com/as400/web/benchmark/AS400_Performance_Capabilities_Reference_V4R5.PDF#page=312)

## Acceptance criteria

- The 5250 screen and command-line lookup return the same published values for a given configuration.
- The P01 and P02 match the handbook examples, and multiple processor or interactive features for a model remain distinguishable.
- Every displayed rating identifies its source, and the lookup distinguishes published zero, IBM's **N/A**, and an unmatched configuration.
