# DFRobot BMV080

The DFRobot module comes with seperate headers, and is the smallest module/board I have seen available. For ease of handling I wired it to a Sparkfun Qwic Adapter using I2C wiring. 

![DFRobot-module](./img/6975.png "style=width:600px")

The I2C address selection is on the top right of the board and 0 Ohm resisters are soldered in the  H/1 and H/1 position for CSB and MISO so by default the I2C address is 0x57

Possible values are:

            CSB      MISO        Addr
            0       0           0x54
            0       1           0x55
            1       0           0x56
            1       1           0x57
0 = Low (L)
1 = High (H)

The I2C/SPI option is selected with a 0 Ohm resister solered on the I2C side by default (top left corner).

According to the DFRobot schematic the power domains VDDL, VDDA, VDDD, VDDIO are all connected together, and are all running at 3.3v. Connected together to GND are VSSA, VSSD and SH. 

![DFRobot-module](./img/6976.png "style=width:600px")

The DFRobot module is compact with less protection covering for the sensor than other modules, however it does have a lens over the laser/diode and it's size and lack of protrusions makes it easy/flexible when considering mounting.

## Wiring

The wrapper does not use a hardware interrupt, and the default values seems work out of the box (and you will need a steady hand and a soldering iron to change them).

I wired the DFRobot module to a Sparkfun Qwic connector wiring 3.3v GND SDA and SCL to the same connections on each board. The Qwic wiring is red for 3.3v, black for GND, blue for SDA and yellow for SCL.  On the PI that looks like this

		3.3v  1 2
		SDA   3 4
		SCL   5 6  GND     


![DFRobot-module](./img/6983.png "style=width:600px")

