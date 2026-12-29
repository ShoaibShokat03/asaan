// Simple loops over lists of fractions: a[i] = b[i] * 0.5 + c[i], and back.
package main

import "fmt"

const size, rounds = 10000, 20000

func step(to, from, more []float64) {
	from, more = from[:len(to)], more[:len(to)]
	for i := range to {
		to[i] = from[i]*0.5 + more[i]
	}
}

func main() {
	a := make([]float64, size)
	b := make([]float64, size)
	c := make([]float64, size)
	for i := range b {
		b[i] = float64(i % 7)
		c[i] = float64(i%100) * 0.25
	}
	for round := 0; round < rounds; round++ {
		step(a, b, c)
		step(b, a, c)
	}
	sum := 0.0
	for i := range a {
		sum += a[i] - b[i]*0.25
	}
	fmt.Println(int(sum * 1000))
}
