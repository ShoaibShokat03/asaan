// The edit distance of two lists: how many changes make one the same as the other?
package main

import "fmt"

const size = 12000

func next(x int) int { return (x*1103515245 + 12345) % 2147483648 }

func main() {
	a := make([]int, size)
	b := make([]int, size)
	x := 42
	for i := range a {
		x = next(x)
		a[i] = (x >> 16) % 4
		x = next(x)
		b[i] = (x >> 16) % 4
	}
	before := make([]int, size+1)
	now := make([]int, size+1)
	for j := range before {
		before[j] = j
		now[j] = j
	}
	for i := 0; i < size; i++ {
		now[0] = i + 1
		for j := 0; j < size; j++ {
			change := before[j]
			if a[i] != b[j] {
				change++
			}
			now[j+1] = min(change, min(before[j+1], now[j])+1)
		}
		before, now = now, before
	}
	fmt.Println(before[size])
}
