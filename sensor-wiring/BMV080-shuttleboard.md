# BMV080 Shuttle board

The Bosch BMV080 Shuttle Board is designed to mount on the App Board 3.1, however it has connectors allowing it do be I2C attached easily to a Raspberry PI. Below shows a PI5 and the BMV080 Shuttle Board.

![PI-ShuttleBoard](./img/6794.jpg "style=width:600px")

On the PI the pins  we will use are :

     3.3v       1 2     GND 1
     SDA        3 4
     SCL        5 6
                7 8
                9 10
                11 12
                13 14   GND 2

The PI 40 pin header is the same across all PI's and I show it below on a PI Zero.

![PI GPIO](./img/PI-GPIO-Header.png "style=width:600")

Pin 1 on the PI 3/4/5 is at the other end of the board from the USB and Ethernet connectors, and it is on the inside. On a PI Zero Pin 1 is up next to the SD Card as shown above.


In the image below on the left hand edge of the  BMV080 Shuttle Board find the P3 and P4 labels, these represent two blocks of header pins.  The P4 block is numbered with pin 1 at the bottom right corner (of this 8 pin block). So in the image above the P4 label you should see CS printed on the board - this is pin2, and at the top left corner SDI/SDA - this is pin 8. 

            SDA         8 7     GND 1
        GND 2(SDO/MISO) 6 5         
            SCL         4 3    3.3v 
            GND 2 (CS)  2 1


The wiring goes 3.3v to 3.3v, SDA to SDA, and so on. The tricky one is the second ground GND 2 where I used one ground  on the PI to connect to two seperate pins on the Shuttle Board.  You do not have to do this as there are multiple grounds on the PI to connect P4/2 and P4/6.

![wiring](./img/6796.jpg "style=width:600px")

The P3 block is also numbered from the bottom right corner, and out of the box jumpers are inserted across all pairs of pins as shown in the image above. Leave the jumpers on.

                        8-7 jumper on
                        6-5 jumper on
                        4-3 jumper on
                        2-1 jumper on 

## Details

### I2C

The basic wiring for I2C is the SCL (Clock), SDA (Data), 3.3v and GND 1 (3.3 volts and ground), and on the PI this is the default Bus 1 wiring for I2C when enabled in raspi-config. 

The GND 2 connections to the Shuttle board P4 block: P4/2 and P4/6 are to pull down the pin 2 (CS) and pin 6 (SDO), which in I2C mode set the Address -  00 is 0x54. Possible values are:

            CS      MISO        Addr
            0       0           0x54
            0       1           0x55
            1       0           0x56
            1       1           0x57

The I2C address and Mode (SPI/I2C) can also be set by soldering resisters on the bottom of the board, see the Bosch Shuttle Board documentation.  

### Power
By defalt the BMV080 Shuttle Board has four jumpers on the P3 block of pins, and these determine the power setup of the Shuttle Board. As configured above the Shuttle Board is drawing maximum power, with all domains running at 3.3v.

The shuttle Board has the following power doamins:
    
    Domain          Voltage
    VDDL                3.3v
    VDDA            2.5v to 3.3v
    VDDD            2.5v to 3.3v
    VDDDIO          1.3v to 3.3v

 This means that it is possible to reduce the voltage in some domains and therefore the power consumed by the device. 
The default jumpers connecting the P3 pins are what is distributing 3.3v across the domains. The  Bosch docmentation explains the domains and the shuttle flyer show the jumper/pin labels. 