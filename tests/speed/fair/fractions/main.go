// The Mandelbrot picture: how many steps do all points need together?
package main

import "fmt"

func stepsOf(cr, ci float64) int {
	r, i := 0.0, 0.0
	steps := 0
	for steps < 300 && r*r+i*i <= 4.0 {
		r, i = r*r-i*i+cr, 2.0*r*i+ci
		steps++
	}
	return steps
}

func main() {
	total := 0
	for y := 0; y < 1000; y++ {
		for x := 0; x < 1000; x++ {
			total += stepsOf(float64(x)*0.0025-2.0, float64(y)*0.0025-1.25)
		}
	}
	fmt.Println(total)
}
