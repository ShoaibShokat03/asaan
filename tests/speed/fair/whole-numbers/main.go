// Collatz: which start up to a million needs the most steps to reach 1?
package main

import "fmt"

func main() {
	best, most := 0, 0
	for start := 1; start <= 1000000; start++ {
		n, steps := start, 0
		for n != 1 {
			if n%2 == 0 {
				n /= 2
			} else {
				n = n*3 + 1
			}
			steps++
		}
		if steps > most {
			most = steps
			best = start
		}
	}
	fmt.Println(best, most)
}
