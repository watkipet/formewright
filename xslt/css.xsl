<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/style">
    <xsl:text>body { font-family: </xsl:text><xsl:value-of select="@body-font"/>
    <xsl:text>; font-size: </xsl:text><xsl:value-of select="@body-size-pt"/>
    <xsl:text>pt; color: </xsl:text><xsl:value-of select="@text-color"/>
    <xsl:text>; }&#10;h1, h2, h3, h4, h5, h6 { color: </xsl:text>
    <xsl:value-of select="@heading-color"/>
    <xsl:text>; }&#10;a { color: </xsl:text><xsl:value-of select="@link-color"/>
    <xsl:text>; }&#10;img { max-width: 100%; height: auto; }&#10;</xsl:text>
  </xsl:template>
</xsl:stylesheet>
