// Two tables of 800 x 800 fractions, multiplied. The values are whole, so the sum is exact.
package main

import "fmt"

const size = 800

func main() {
	a := make([]float64, size*size)
	b := make([]float64, size*size)
	c := make([]float64, size*size)
	for i := 0; i < size; i++ {
		for j := 0; j < size; j++ {
			a[i*size+j] = float64((i*3 + j*7) % 100)
			b[i*size+j] = float64((i*5 + j*11) % 100)
		}
	}
	for i := 0; i < size; i++ {
		to := c[i*size : (i+1)*size]
		for k := 0; k < size; k++ {
			value := a[i*size+k]
			from := b[k*size : (k+1)*size]
			for j := range to {
				to[j] += value * from[j]
			}
		}
	}
	sum, corner := 0.0, 0.0
	for _, value := range c {
		sum += value
	}
	for i := 0; i < size; i++ {
		corner += c[i*size+i]
	}
	fmt.Println(int(sum), int(corner))
}
