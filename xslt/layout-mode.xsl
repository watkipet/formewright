<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:choose>
      <xsl:when test="layout[@mode = 'fixed']">fixed</xsl:when>
      <xsl:when test="layout[not(@mode) or @mode = 'flow']">flow</xsl:when>
      <xsl:otherwise>
        <xsl:message terminate="yes">Expected a layout element with mode 'fixed', mode 'flow', or no mode.</xsl:message>
      </xsl:otherwise>
    </xsl:choose>
  </xsl:template>
</xsl:stylesheet>
