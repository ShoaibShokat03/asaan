// 40 million small numbers, one byte each: fills them, adds neighbours, and counts how often each value is there.
package main

import "fmt"

const size = 40000000

func main() {
	data := make([]byte, size)
	var counts [256]int
	x, sum := 42, 0
	for i := range data {
		x = (x*1103515245 + 12345) % 2147483648
		data[i] = byte(x >> 16 & 255)
	}
	for round := 1; round <= 3; round++ {
		for i := 1; i < len(data); i++ {
			data[i] += data[i-1]
		}
		for _, value := range data {
			counts[value] += round
		}
	}
	for i, n := range counts {
		sum += n * i
	}
	fmt.Println(sum, counts[0], counts[255])
}
