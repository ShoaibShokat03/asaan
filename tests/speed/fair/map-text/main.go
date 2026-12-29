// Makes 2 million texts and counts them in a map, then asks for 400,000.
package main

import (
	"fmt"
	"strconv"
)

func main() {
	counts := map[string]int{}
	x, sum, missing := 42, 0, 0
	for i := 0; i < 2000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		counts["key"+strconv.Itoa((x>>8)%200000)]++
	}
	for i := 0; i < 400000; i++ {
		if n, ok := counts["key"+strconv.Itoa(i)]; ok {
			sum += n * (i % 7)
		} else {
			missing++
		}
	}
	fmt.Println(len(counts), sum, missing)
}
