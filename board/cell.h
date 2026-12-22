/* Optional measured, discharging profile for this board and cell.
   Enter {ADC count, reference percent} pairs before the end marker.
   Leave empty when calibration is unavailable. */
static const cell_point_t cell_profile[] = {
    {0,0} /* end marker, excluded from interpolation */
};
