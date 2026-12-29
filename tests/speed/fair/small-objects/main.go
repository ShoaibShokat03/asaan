// Makes 10 million small objects. A list keeps the last ones, so each new object takes the place of an old one.
package main

import "fmt"

type Point struct{ x, y int }

func main() {
	places := make([]*Point, 1000)
	for i := range places {
		places[i] = &Point{i, 0}
	}
	x, sum := 42, 0
	for i := 1; i <= 10000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		at := (x >> 16) % 1000
		old := places[at]
		sum += old.x - old.y
		places[at] = &Point{i, x % 1000}
	}
	fmt.Println(sum)
}
