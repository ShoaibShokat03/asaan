// Makes 3 million numbers and sorts them.
package main

import (
	"fmt"
	"slices"
)

const size = 3000000

func main() {
	list := make([]int, 0, size)
	x, sum := 42, 0
	for i := 0; i < size; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		list = append(list, x)
	}
	slices.Sort(list)
	for i, item := range list {
		sum += item % 1000 * (i % 1000)
	}
	fmt.Println(list[0], list[size-1], sum)
}
