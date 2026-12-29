// Counts 3 million numbers in a map, then asks for 3 million.
package main

import "fmt"

const count = 3000000

func main() {
	counts := map[int]int{}
	x, sum, missing := 42, 0, 0
	for i := 0; i < count; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		counts[(x>>8)%500000]++
	}
	for i := 0; i < count; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		if n, ok := counts[(x>>8)%1000000]; ok {
			sum += n
		} else {
			missing++
		}
	}
	fmt.Println(len(counts), sum, missing)
}
