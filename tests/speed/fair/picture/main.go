// A picture of 1920 x 1080: makes the colours, turns them to gray, and blurs the gray picture 20 times.
package main

import (
	"fmt"
	"slices"
)

const width, height, points = 1920, 1080, 1920 * 1080

func main() {
	colours := make([]byte, points*3)
	gray := make([]byte, points)
	x := 42
	for i := 0; i < points; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		colours[i*3] = byte(i % width & 255)
		colours[i*3+1] = byte(i / width & 255)
		colours[i*3+2] = byte(x >> 16 & 255)
	}
	for i := range gray {
		gray[i] = byte((int(colours[i*3])*77 + int(colours[i*3+1])*150 + int(colours[i*3+2])*29) >> 8)
	}
	next := slices.Clone(gray)
	for round := 0; round < 20; round++ {
		for row := 1; row < height-1; row++ {
			above := gray[(row-1)*width : row*width]
			here := gray[row*width : (row+1)*width]
			below := gray[(row+1)*width : (row+2)*width]
			to := next[row*width : (row+1)*width]
			for at := 1; at < width-1; at++ {
				sum := int(above[at-1]) + int(above[at]) + int(above[at+1]) +
					int(here[at-1]) + int(here[at]) + int(here[at+1]) +
					int(below[at-1]) + int(below[at]) + int(below[at+1])
				to[at] = byte(sum / 9)
			}
		}
		gray, next = next, gray
	}
	check := 0
	for _, value := range gray {
		check = (check*31 + int(value)) % 1000000007
	}
	fmt.Println(check)
}
